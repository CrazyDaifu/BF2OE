# Protected delta independent review

Independent reviewer found no remaining substantive blocker for source delta
freeze/Windows merge. All protected production tests passed: manager85, receipt29,
actual-source ASM864, wholebatch20 and existing regressions. Same-manager recovery
after ordinary protection rejection was independently checked and is now asserted
for every 13-negative × two-policy case in the main85 suite.

Reviewed production SHA256:
- diagnostic_dll.cpp: 037de79ad51e4558fefd9887ed5fda78be3bf6e6d12bc5f89611d708da530eda
- apply_manager.hpp: b629acdf6ddb6d2c9a5f818b578a00fe63c319b48a40847a7f5805e29d02ece4
- protection_receipt.hpp: bf6afea9463b0be6422f953783ebed841c828f6f83051a6a3aae2d36064bbdf3

Observed GUI scope proves current native GUI Transform dynamic scope, not an
entire GUI tree/singleton or arbitrary effect safety. Unsupported paths and the
conservative write/target restrictions are listed in PROTECTION_DELTA.md.
Windows actual D3D/native fixtures remain compile-only source here, not passed.
