from pathlib import Path
import hashlib
r=Path(__file__).resolve().parent/'component';b=(r/'build/HudCorrective.dll').read_bytes()
if not b or b[:2]!=b'MZ':raise ValueError('invalid DLL; no identity published')
(r/'src/product_dll_identity.generated.hpp').write_text('#pragma once\nnamespace hud_product {static const char DllSHA256[]="'+hashlib.sha256(b).hexdigest()+'";}\n')
