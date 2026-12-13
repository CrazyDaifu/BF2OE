from pathlib import Path
import argparse
import ctypes
import hashlib
import json
import struct

import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_32


SOURCE_SHA256 = "F4BFD552017FC60B3CF055D33D756429F824F3B7C9987925DB41F010916FADA9"
SOURCE_BASE = 0x00400000
CALL_RVA = 0x000CF4B9
ORIGINAL_TARGET_RVA = None  # Dynamic virtual target [EDX+14], never cache it.
CALL_BYTES = bytes.fromhex("DD 1C 24 FF 52 14")
IAT_RVAS = {
    "GetModuleHandleA": 0x0047F148,
    "GetProcAddress": 0x0047F14C,
    "GetCurrentThread": 0x0047F180,
}
TRACE_SIZE = 64


def sha(data):
    return hashlib.sha256(data).hexdigest().upper()


def align(value, boundary):
    return (value + boundary - 1) // boundary * boundary


def imported_iat_rvas(pe):
    result = {}
    for descriptor in pe.DIRECTORY_ENTRY_IMPORT:
        for symbol in descriptor.imports:
            if symbol.name:
                name = symbol.name.decode("ascii", errors="replace")
                result[name] = symbol.address - pe.OPTIONAL_HEADER.ImageBase
    return result


def verify_sec_image(path):
    if not hasattr(ctypes, "WinDLL"):
        raise RuntimeError("SEC_IMAGE verification requires Windows")
    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel32.CreateFileW.argtypes = [ctypes.c_wchar_p, ctypes.c_uint32,
                                    ctypes.c_uint32, ctypes.c_void_p,
                                    ctypes.c_uint32, ctypes.c_uint32,
                                    ctypes.c_void_p]
    kernel32.CreateFileW.restype = ctypes.c_void_p
    kernel32.CreateFileMappingW.argtypes = [ctypes.c_void_p, ctypes.c_void_p,
                                            ctypes.c_uint32, ctypes.c_uint32,
                                            ctypes.c_uint32, ctypes.c_wchar_p]
    kernel32.CreateFileMappingW.restype = ctypes.c_void_p
    kernel32.MapViewOfFile.argtypes = [ctypes.c_void_p, ctypes.c_uint32,
                                      ctypes.c_uint32, ctypes.c_uint32,
                                      ctypes.c_size_t]
    kernel32.MapViewOfFile.restype = ctypes.c_void_p
    kernel32.UnmapViewOfFile.argtypes = [ctypes.c_void_p]
    kernel32.CloseHandle.argtypes = [ctypes.c_void_p]

    invalid = ctypes.c_void_p(-1).value
    file_handle = kernel32.CreateFileW(str(path), 0x80000000, 0x7, None,
                                       3, 0x80, None)
    if file_handle == invalid:
        raise ctypes.WinError(ctypes.get_last_error())
    mapping = None
    view = None
    try:
        mapping = kernel32.CreateFileMappingW(file_handle, None,
                                               0x01000002, 0, 0, None)
        if not mapping:
            raise ctypes.WinError(ctypes.get_last_error())
    finally:
        if mapping:
            kernel32.CloseHandle(mapping)
        kernel32.CloseHandle(file_handle)


def verify_call_and_abi(source_pe, payload_pe, symbols):
    call = source_pe.get_data(CALL_RVA, len(CALL_BYTES))
    if call != CALL_BYTES:
        raise ValueError(f"Callsite bytes drifted: {call.hex().upper()}")
    md = Cs(CS_ARCH_X86, CS_MODE_32)
    original_insns = list(md.disasm(call, CALL_RVA))
    if [(i.mnemonic,i.op_str) for i in original_insns] != [('fstp','qword ptr [esp]'),('call','dword ptr [edx + 0x14]')]:
        raise ValueError('AI window decode drift')
    if source_pe.get_data(0xd10ee,5)!=bytes.fromhex('e87de3ffff'):
        raise ValueError('Broad CF470 call must remain original')
    wrapper_rva = symbols["AffinityWrapper"] - payload_pe.OPTIONAL_HEADER.ImageBase
    bridge=list(md.disasm(payload_pe.get_data(wrapper_rva,16),wrapper_rva))[:3]
    if [(i.mnemonic,i.op_str) for i in bridge[:2]]!=[('fstp','qword ptr [esp + 4]'),('mov','edx, dword ptr [edx + 0x14]')] or bridge[2].mnemonic!='jmp':
        raise ValueError('AI FPU/dynamic-target bridge changed')
    scope_rva=symbols['AiScopedWrapper']-payload_pe.OPTIONAL_HEADER.ImageBase
    if int(bridge[2].op_str,16)!=scope_rva:
        raise ValueError('Bridge must tail-transfer to scoped fastcall wrapper')
    scope_insns=list(md.disasm(payload_pe.get_data(scope_rva,wrapper_rva-scope_rva),scope_rva))
    if not any(i.mnemonic=='ret' and i.op_str=='8' for i in scope_insns):
        raise ValueError('Scoped wrapper must clean double8')
    if any(i.mnemonic=='ret' and i.op_str!='8' for i in scope_insns):
        raise ValueError('Unexpected scoped wrapper cleanup')
    if b'SetProcessDefaultCpuSets' in payload_pe.__data__ or b'SetThreadSelectedCpuSets' in payload_pe.__data__:
        raise ValueError('CPU Set setter must not be present')


def build(source_path, payload_path, out_dir):
    original = source_path.read_bytes()
    source_hash = sha(original)
    if source_hash != SOURCE_SHA256:
        raise ValueError(f"Source hash mismatch: {source_hash}")

    src = pefile.PE(data=original)
    payload = pefile.PE(str(payload_path))
    if src.FILE_HEADER.Machine != 0x14C or payload.FILE_HEADER.Machine != 0x14C:
        raise ValueError("Only x86 PE images are supported")
    if src.OPTIONAL_HEADER.ImageBase != SOURCE_BASE:
        raise ValueError("Source image base drifted")
    if src.get_overlay_data_start_offset() is not None:
        raise ValueError("Unexpected source overlay")
    if payload.OPTIONAL_HEADER.DATA_DIRECTORY[1].VirtualAddress:
        raise ValueError("Payload must remain import-free")
    if payload.OPTIONAL_HEADER.DATA_DIRECTORY[9].VirtualAddress:
        raise ValueError("Payload must not require TLS initialization")
    if "AffinityWrapper" not in {s.name.decode() for s in payload.DIRECTORY_ENTRY_EXPORT.symbols}:
        raise ValueError("Payload export AffinityWrapper is missing")
    if "AffinityTraceData" not in {s.name.decode() for s in payload.DIRECTORY_ENTRY_EXPORT.symbols}:
        raise ValueError("Payload export AffinityTraceData is missing")

    actual_iat = imported_iat_rvas(src)
    for name, expected_rva in IAT_RVAS.items():
        if actual_iat.get(name) != expected_rva:
            raise ValueError(f"IAT drift for {name}: {actual_iat.get(name)!r}")
    verify_call_and_abi(src, payload, {
        s.name.decode(): payload.OPTIONAL_HEADER.ImageBase + s.address
        for s in payload.DIRECTORY_ENTRY_EXPORT.symbols
    })

    base = src.OPTIONAL_HEADER.ImageBase
    first_payload_rva = min(s.VirtualAddress for s in payload.sections
                            if s.Misc_VirtualSize)
    payload.relocate_image(base + src.OPTIONAL_HEADER.SizeOfImage - first_payload_rva)
    displacement = payload.OPTIONAL_HEADER.ImageBase - base
    symbols = {s.name.decode(): payload.OPTIONAL_HEADER.ImageBase + s.address
               for s in payload.DIRECTORY_ENTRY_EXPORT.symbols}

    data = bytearray(original)
    call_offset = src.get_offset_from_rva(CALL_RVA)
    original_call = bytes(data[call_offset:call_offset + len(CALL_BYTES)])
    relative = symbols["AffinityWrapper"] - (base + CALL_RVA + 5)
    data[call_offset:call_offset + len(CALL_BYTES)] = b"\xE8" + struct.pack("<i", relative) + b'\x90'

    payload_sections = {s.Name.rstrip(b"\0"): s for s in payload.sections
                        if s.Misc_VirtualSize}
    if set(payload_sections) != {b".text", b".rdata", b".data", b".reloc"}:
        raise ValueError(f"Unexpected payload sections: {sorted(payload_sections)}")
    text_section = payload_sections[b".text"]
    rdata_section = payload_sections[b".rdata"]
    data_section = payload_sections[b".data"]
    payload_reloc_section = payload_sections[b".reloc"]
    if not (text_section.VirtualAddress < rdata_section.VirtualAddress <
            data_section.VirtualAddress < payload_reloc_section.VirtualAddress):
        raise ValueError("Payload section order changed")

    directory = src.OPTIONAL_HEADER.DATA_DIRECTORY[5]
    if not directory.VirtualAddress or not directory.Size:
        raise ValueError("Source image has no base relocation directory")
    reloc = bytearray(src.get_data(directory.VirtualAddress, directory.Size))
    for block in payload.DIRECTORY_ENTRY_BASERELOC:
        entries = []
        for entry in block.entries:
            if entry.type not in (0, 3):
                raise ValueError(f"Unsupported relocation type {entry.type}")
            if entry.type:
                entries.append((entry.type << 12) | (entry.rva & 0xFFF))
        if len(entries) % 2:
            entries.append(0)
        if entries:
            reloc += struct.pack("<II", displacement + block.struct.VirtualAddress,
                                 8 + 2 * len(entries))
            reloc += struct.pack("<" + "H" * len(entries), *entries)

    # Keep .text RX and merge .rdata, .data and the relocation table into one
    # non-executable RW section. Their relative RVAs remain unchanged, so the
    # payload's HIGHLOW fixups stay valid while using only two PE headers.
    combined_rva = displacement + rdata_section.VirtualAddress
    reloc_rva = displacement + payload_reloc_section.VirtualAddress
    combined = bytearray(reloc_rva - combined_rva + len(reloc))
    for section in (rdata_section, data_section):
        offset = section.VirtualAddress - rdata_section.VirtualAddress
        chunk = section.get_data()[:section.Misc_VirtualSize]
        combined[offset:offset + len(chunk)] = chunk
    reloc_offset = reloc_rva - combined_rva
    combined[reloc_offset:reloc_offset + len(reloc)] = reloc
    section_align = src.OPTIONAL_HEADER.SectionAlignment
    added = [
        (b".aip0", displacement + text_section.VirtualAddress,
         text_section.Misc_VirtualSize,
         text_section.get_data()[:text_section.Misc_VirtualSize],
         text_section.Characteristics),
        (b".aip1", combined_rva, len(combined), combined, 0xC0000040),
    ]
    if min(item[1] for item in added) < src.OPTIONAL_HEADER.SizeOfImage:
        raise ValueError("Payload overlaps original image")

    section_table = src.sections[0].get_file_offset()
    old_count = src.FILE_HEADER.NumberOfSections
    table_end = section_table + 40 * (old_count + len(added))
    if table_end > src.OPTIONAL_HEADER.SizeOfHeaders or any(
            original[section_table + 40 * old_count:table_end]):
        raise ValueError("Insufficient empty PE section-header space")

    file_align = src.OPTIONAL_HEADER.FileAlignment
    for index, (name, rva, size, raw, flags) in enumerate(added):
        raw_offset = align(len(data), file_align)
        raw_size = align(len(raw), file_align)
        data += bytes(raw_offset - len(data)) + raw + bytes(raw_size - len(raw))
        header = struct.pack("<8sIIIIIIHHI", name, size, rva, raw_size,
                             raw_offset, 0, 0, 0, 0, flags)
        offset = section_table + 40 * (old_count + index)
        data[offset:offset + 40] = header

    def put_optional(field, value):
        struct.pack_into("<I", data,
                         src.OPTIONAL_HEADER.get_field_absolute_offset(field), value)

    struct.pack_into("<H", data,
                     src.FILE_HEADER.get_field_absolute_offset("NumberOfSections"),
                     old_count + len(added))
    put_optional("SizeOfImage", align(reloc_rva + len(reloc), section_align))
    put_optional("SizeOfCode", src.OPTIONAL_HEADER.SizeOfCode + sum(
        align(len(item[3]), file_align) for item in added if item[4] & 0x20))
    put_optional("SizeOfInitializedData", src.OPTIONAL_HEADER.SizeOfInitializedData + sum(
        align(len(item[3]), file_align) for item in added if item[4] & 0x40))
    struct.pack_into("<II", data, directory.get_file_offset(), reloc_rva, len(reloc))
    checksum_offset = src.OPTIONAL_HEADER.get_field_absolute_offset("CheckSum")
    struct.pack_into("<I", data, checksum_offset, 0)
    struct.pack_into("<I", data, checksum_offset,
                     pefile.PE(data=bytes(data)).generate_checksum())

    allowed = set(range(call_offset, call_offset + len(CALL_BYTES)))
    changed_original = {i for i in range(src.OPTIONAL_HEADER.SizeOfHeaders,
                                         len(original)) if data[i] != original[i]}
    if not changed_original <= allowed:
        raise ValueError("Unexpected changes outside the declared callsite")

    final = pefile.PE(data=bytes(data))
    if not final.verify_checksum():
        raise ValueError("Candidate PE checksum failed")
    if final.OPTIONAL_HEADER.AddressOfEntryPoint != src.OPTIONAL_HEADER.AddressOfEntryPoint:
        raise ValueError("Candidate entrypoint changed")
    expected_rva = align(final.OPTIONAL_HEADER.SizeOfHeaders, section_align)
    for section in final.sections:
        if section.VirtualAddress != expected_rva:
            raise ValueError("Image sections are not contiguous")
        expected_rva = align(section.VirtualAddress + max(section.Misc_VirtualSize,
                                                          section.SizeOfRawData),
                             section_align)

    candidate_path = out_dir / "BF2.exe"
    manifest_path = out_dir / "manifest.json"
    if candidate_path.exists() or manifest_path.exists():
        raise FileExistsError("Candidate output already exists; refusing overwrite")
    candidate_path.write_bytes(data)
    verify_sec_image(candidate_path)

    trace_va = symbols["AffinityTraceData"]
    trace_rva = trace_va - base
    trace_section = next(s for s in final.sections
                         if s.VirtualAddress <= trace_rva <
                         s.VirtualAddress + s.Misc_VirtualSize)
    if not (trace_section.Characteristics & 0x80000000) or (
            trace_section.Characteristics & 0x20000000):
        raise ValueError("Affinity trace must be writable and non-executable")

    manifest = {
        "source": str(source_path),
        "source_sha256": source_hash,
        "candidate": str(candidate_path),
        "candidate_sha256": sha(data),
        "payload_sha256": sha(payload_path.read_bytes()),
        "payload_source_sha256": sha(Path(__file__).with_name("AffinityPayload.cpp").read_bytes()),
        "payload_definition_sha256": sha(Path(__file__).with_name("Payload.def").read_bytes()),
        "builder_sha256": sha(Path(__file__).read_bytes()),
        "patched_module": "BF2.exe only",
        "callsite_rva": hex(CALL_RVA),
        "original_call_bytes": original_call.hex(" ").upper(),
        "original_target": "dynamic current AI service vtable + 0x14",
        "candidate_call_bytes": data[call_offset:call_offset + len(CALL_BYTES)].hex(" ").upper(),
        "wrapper_va": hex(symbols["AffinityWrapper"]),
        "trace_rva": hex(trace_rva),
        "trace_size": TRACE_SIZE,
        "target_logical_processor_mask": "0x2",
        "behavior": "AI-service-only synchronous double8 callback; restore hard affinity; never assign CPU Sets; preserve external hard restrictions",
        "static_checks": "pass",
        "windows_sec_image_mapping": "pass; no code executed",
        "gameplay_runtime": "not tested",
    }
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n",
                             encoding="utf-8")
    if sha(source_path.read_bytes()) != source_hash:
        raise ValueError("Source changed during candidate generation")
    print(json.dumps(manifest, indent=2))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--payload", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    build(args.source, args.payload, args.out)
