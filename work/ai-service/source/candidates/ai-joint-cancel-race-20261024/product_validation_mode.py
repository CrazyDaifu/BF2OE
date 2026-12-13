"""One loaded Config debug flag governs all optional audit work.

Compact ABI v1 binds payload/owner/publisher and both host consumers to one
fresh mapping nonce and actual Config debug flag. Existing complete code-window
admission and native current-value freshness comparisons remain mandatory.
This ABI does not claim a write-domain epoch or live qualification.
"""
from dataclasses import dataclass

COMPACT_RUNTIME_ABI = 1
REQUIRED_COMPACT_RUNTIME_ABI = 1


@dataclass(frozen=True)
class ValidationMode:
    debug: bool

    @classmethod
    def from_loaded_flag(cls, value):
        if type(value) is not bool:
            raise ValueError('mode must come from validated loaded Config debug flag')
        return cls(value)

    @property
    def name(self):
        return 'debug-full' if self.debug else 'normal-compact'

    @property
    def full_content_audit(self): return self.debug
    @property
    def full_proof(self): return self.debug
    @property
    def output_reconciliation(self): return self.debug
    @property
    def numeric_oracle(self): return self.debug
    @property
    def repeat_diagnostic_identity(self): return self.debug


def require_runtime_mode(debug):
    mode=ValidationMode.from_loaded_flag(debug)
    if not debug and COMPACT_RUNTIME_ABI != REQUIRED_COMPACT_RUNTIME_ABI:
        raise RuntimeError('normal compact runtime ABI is not implemented/verified; admission refused before allocation')
    return mode
