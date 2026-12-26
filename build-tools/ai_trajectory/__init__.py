"""Build the AIDLL team's optional height integrator over the verified ordinary and bridge inputs."""
import hashlib
from pathlib import Path
import struct
import subprocess
import tempfile

import pefile

HERE = Path(__file__).resolve().parent
EXPORT = b"BF2OEConfigureBotTrajectoryV1"
HOOK_RVA = 0x11E59A
HOOK_OFFSET = 0x80
ORIGINAL_HOOK = bytes.fromhex("8D 9B 00 00 00 00")
ZERO_RVA = 0x137594
HALF_RVA = 0x137D14


def sha(data):
    return hashlib.sha256(data).hexdigest()


def align(value, boundary):
    return (value + boundary - 1) // boundary * boundary


def require(condition, message):
    if not condition:
        raise ValueError(message)


def assemble(ml, scratch, code_rva, state_rva):
    layout = {
        "CODE_RVA": code_rva, "STATE_RVA": state_rva, "HOOK_OFFSET": HOOK_OFFSET,
        "NATIVE_RVA": 0x11E5A0, "FINISH_RVA": 0x11E73F, "CALLER_RVA": 0x11ED91,
        "ZERO_RVA": ZERO_RVA, "HALF_RVA": HALF_RVA,
    }
    (scratch / "image_layout.inc").write_text(
        "".join(f"{key} equ 0{value:X}h\n" for key, value in layout.items()), encoding="ascii"
    )
    subprocess.run(
        [str(ml), "/nologo", "/c", "/coff", "/WX", f"/I{scratch}", "/Foheight_loop.obj",
         str(HERE / "height_loop.asm")],
        cwd=scratch, check=True,
    )
    obj = (scratch / "height_loop.obj").read_bytes()
    machine, section_count = struct.unpack_from("<HH", obj)
    require(machine == 0x14C, "Expected an x86 COFF object")
    code_sections = []
    for i in range(section_count):
        _, _, _, size, offset, _, _, relocations, _, flags = struct.unpack_from(
            "<8sIIIIIIHHI", obj, 20 + i * 40
        )
        if flags & 0x20:
            require(relocations == 0 and size > HOOK_OFFSET, "Expected position-independent code")
            code_sections.append(obj[offset:offset + size])
    require(len(code_sections) == 1, "Expected one assembler code section")
    return code_sections[0]


def make_exports(pe, directory_rva, code_rva):
    original = pe.DIRECTORY_ENTRY_EXPORT.struct
    functions = list(struct.unpack(
        f"<{original.NumberOfFunctions}I", pe.get_data(original.AddressOfFunctions, 4 * original.NumberOfFunctions)
    ))
    symbols = pe.DIRECTORY_ENTRY_EXPORT.symbols
    require(all(not s.forwarder and s.name for s in symbols), "Unexpected original export table")
    names = {s.name: s.ordinal - original.Base for s in symbols}
    require(EXPORT not in names and len(functions) < 65535, "New export or ordinal unavailable")
    names[EXPORT] = len(functions)
    functions.append(code_rva)

    eat_rva = directory_rva + 40
    names_rva = eat_rva + 4 * len(functions)
    ordinals_rva = names_rva + 4 * len(names)
    string_rva = ordinals_rva + 2 * len(names)
    strings = bytearray(pe.get_string_at_rva(original.Name) + bytes(1))
    name_ptrs = bytearray()
    ordinals = bytearray()
    for name, index in sorted(names.items()):
        name_ptrs += struct.pack("<I", string_rva + len(strings))
        ordinals += struct.pack("<H", index)
        strings += name + bytes(1)
    directory = struct.pack(
        "<IIHHIIIIIII", original.Characteristics, original.TimeDateStamp,
        original.MajorVersion, original.MinorVersion, string_rva, original.Base,
        len(functions), len(names), eat_rva, names_rva, ordinals_rva,
    )
    return directory + struct.pack(f"<{len(functions)}I", *functions) + name_ptrs + ordinals + strings


def append_section(image, header, name, rva, content, flags, file_alignment):
    raw_offset = align(len(image), file_alignment)
    raw_size = align(len(content), file_alignment)
    image.extend(bytes(raw_offset - len(image)))
    image.extend(content.ljust(raw_size, bytes(1)))
    struct.pack_into("<8sIIIIIIHHI", image, header, name, len(content), rva,
                     raw_size, raw_offset, 0, 0, 0, 0, flags)
    return raw_size


def jump(site, target):
    return bytes([0xe9]) + struct.pack("<i", target - (site + 5))


def verify(base, candidate, code_rva, state_rva):
    require(candidate.OPTIONAL_HEADER.AddressOfEntryPoint == base.OPTIONAL_HEADER.AddressOfEntryPoint,
            "Original entry point changed")
    require(candidate.OPTIONAL_HEADER.ImageBase == base.OPTIONAL_HEADER.ImageBase,
            "Preferred image base changed")
    require(candidate.get_data(HOOK_RVA, 6) == jump(HOOK_RVA, code_rva + HOOK_OFFSET) + bytes([0x90]),
            "Incorrect integration jump")
    require(candidate.get_dword_at_rva(state_rva) == 0, "Trajectory option must start disabled")
    for old, new in zip(base.sections, candidate.sections):
        after = bytearray(new.get_data())
        if old.contains_rva(HOOK_RVA):
            offset = HOOK_RVA - old.VirtualAddress
            after[offset:offset + len(ORIGINAL_HOOK)] = ORIGINAL_HOOK
        require(old.get_data() == after and old.dump() == new.dump(), f"Base section {old.Name!r} changed")
    for i, (a, b) in enumerate(zip(base.OPTIONAL_HEADER.DATA_DIRECTORY, candidate.OPTIONAL_HEADER.DATA_DIRECTORY)):
        if i:
            require((a.VirtualAddress, a.Size) == (b.VirtualAddress, b.Size), f"Unexpected PE directory change at {i}")
    old_exports = {(s.name, s.ordinal, s.address) for s in base.DIRECTORY_ENTRY_EXPORT.symbols}
    new_exports = {(s.name, s.ordinal, s.address) for s in candidate.DIRECTORY_ENTRY_EXPORT.symbols}
    require(old_exports < new_exports and len(new_exports) == len(old_exports) + 1, "Original exports changed")
    symbol, = new_exports - old_exports
    require(symbol[0] == EXPORT and symbol[2] == code_rva, "Unexpected new export")
    require(candidate.verify_checksum(), "Incorrect PE checksum")
    return symbol[1]


def build_variant(ml, scratch, source, expected_sha):
    raw = source.read_bytes()
    require(sha(raw) == expected_sha, f"Incompatible input SHA-256: {source}")
    base = pefile.PE(data=raw)
    opt = base.OPTIONAL_HEADER
    require(base.FILE_HEADER.Machine == 0x14C and opt.Magic == 0x10B, "Expected a PE32 x86 AIDLL")
    require(base.get_overlay_data_start_offset() is None and not opt.DATA_DIRECTORY[4].VirtualAddress,
            "Unexpected file overlay or certificate")
    require(base.get_data(ZERO_RVA, 4) == bytes(4) and base.get_dword_at_rva(HALF_RVA) == 0x3f000000,
            "Native constants changed")
    require(
        base.get_data(HOOK_RVA, len(ORIGINAL_HOOK)) == ORIGINAL_HOOK
        and sha(base.get_data(0x11E520, 0x23A)) == "182c9a1fbad8ffadd08af5fc6e70409c4152a35b61fcf56751f3331fbf3bc0e3"
        and sha(base.get_data(0x11ED8C, 0xCE)) == "b9ccaec741cff079ae57ca18719770ed6e0c09358221ceb9688e314ae0b8dd33",
        "Integrator or Y consumer differs from the validated code",
    )
    header = base.sections[-1].get_file_offset() + 40
    require(header + 80 <= opt.SizeOfHeaders and not any(raw[header:header + 80]),
            "No room for two section headers")
    code_rva = opt.SizeOfImage
    state_rva = code_rva + opt.SectionAlignment
    code = assemble(ml, scratch, code_rva, state_rva)
    exports_rva = code_rva + align(len(code), 4)
    exports = make_exports(base, exports_rva, code_rva)
    payload = code.ljust(exports_rva - code_rva, bytes(1)) + exports
    require(len(payload) <= opt.SectionAlignment, "Trajectory code/export data overlap the state page")

    image = bytearray(raw)
    code_size = append_section(image, header, b".bthx", code_rva, payload, 0x60000020, opt.FileAlignment)
    state_size = append_section(image, header + 40, b".bthd", state_rva, bytes(4), 0xC0000040, opt.FileAlignment)
    hook_offset = base.get_offset_from_rva(HOOK_RVA)
    image[hook_offset:hook_offset + 6] = jump(HOOK_RVA, code_rva + HOOK_OFFSET) + bytes([0x90])
    struct.pack_into("<H", image, base.FILE_HEADER.get_field_absolute_offset("NumberOfSections"), len(base.sections) + 2)
    for field, value in (
        ("SizeOfImage", state_rva + opt.SectionAlignment),
        ("SizeOfCode", opt.SizeOfCode + code_size),
        ("SizeOfInitializedData", opt.SizeOfInitializedData + state_size),
        ("CheckSum", 0),
    ):
        struct.pack_into("<I", image, opt.get_field_absolute_offset(field), value)
    struct.pack_into("<II", image, opt.DATA_DIRECTORY[0].get_file_offset(), exports_rva, len(exports))
    checksum = pefile.PE(data=bytes(image), fast_load=True).generate_checksum()
    struct.pack_into("<I", image, opt.get_field_absolute_offset("CheckSum"), checksum)

    result = bytes(image)
    candidate = pefile.PE(data=result)
    ordinal = verify(base, candidate, code_rva, state_rva)
    receipt = {
        "input": str(source), "input_sha256": expected_sha.upper(), "sha256": sha(result).upper(),
        "file_bytes": len(result), "image_bytes": candidate.OPTIONAL_HEADER.SizeOfImage,
        "section_count": len(candidate.sections), "entry_rva": opt.AddressOfEntryPoint,
        "configure_export": EXPORT.decode("ascii"), "configure_rva": code_rva, "configure_ordinal": ordinal,
        "default_enabled": False, "code_entry_rva": code_rva + HOOK_OFFSET, "state_rva": state_rva,
        "patch_rva": HOOK_RVA, "patch_original": ORIGINAL_HOOK.hex(),
        "patch_candidate": candidate.get_data(HOOK_RVA, 6).hex(),
    }
    return result, receipt



def prepare_pair(ml, scratch, ordinary, bridge, abi, binding):
    # The immutable V022 remains the provenance of the 17 original dispatch windows.
    base = ordinary.read_bytes()
    binding.validate_bridge(bridge.read_bytes(), abi, base)
    with tempfile.TemporaryDirectory(dir=scratch, prefix="trajectory-") as directory:
        plain, _ = build_variant(ml, Path(directory), ordinary, binding.BASE_SHA)
        enhanced, receipt = build_variant(ml, Path(directory), bridge, abi["image_sha256"].lower())
    updated = dict(abi, image_sha256=receipt["sha256"], image_size=receipt["image_bytes"],
                   file_size=receipt["file_bytes"])
    binding.validate_bridge(enhanced, updated, base)
    return plain, enhanced, updated
