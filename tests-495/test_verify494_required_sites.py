"""Source/registration guards, not a substitute for executing Verify494 on Windows."""
import json
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]


def coverage(required, observed, owned, declaration_only):
    # Mirror the intentionally bounded verifier decision, including fail-closed exception.
    if not declaration_only <= required or declaration_only & (observed | owned):
        raise ValueError('declaration-only exception requires review')
    if not required - declaration_only <= observed:
        raise ValueError('missing actual required group')


class RequiredSites(unittest.TestCase):
    def setUp(self):
        self.source = (ROOT / 'tests-unified/Verify494.cs').read_text('utf-8-sig')
        registry = json.loads((ROOT / 'work/bf2-native/settings-registry.json').read_text('utf-8-sig'))
        self.required = {r['group'] for r in registry['sharedDispatchExpressions'] if r.get('mandatoryInfrastructure') or 'fixedFeatureSourceExpression' in r}
        self.exception = {'reload-visual', 'presentation-shared'}
        self.active = self.required - self.exception

    def test_real_source_retains_fail_closed_coverage_and_byte_checks(self):
        compact = re.sub(r'\s+', '', self.source)
        for token in ('vardeclarationOnly=new[]{"reload-visual","presentation-shared"};', 'varrequiredSiteGroups=mandatory.Except(declarationOnly).ToArray();', 'requiredSiteGroups.All(g=>observed.Contains(g))', 'Prop(catalog,"Conditional")', 'Prop(catalog,"OwnedSites")', 'SequenceEqual(after)', 'Check(enabled,'):
            self.assertIn(token, compact)
        self.assertIn('!((IEnumerable)Prop(catalog,"Conditional")).Cast<object>().Any(p=>(string)Prop(p,"Group")==group)', compact)
        self.assertIn('!((IEnumerable)Prop(catalog,"OwnedSites")).Cast<object>().Any(p=>(string)Prop(p,"Group")==group)', compact)
        self.assertNotIn('mandatory.Intersect(observed)', compact)

    def test_reviewed_exception_has_no_source_emission_or_declared_site(self):
        assemble = (ROOT / 'work/native/assemble.py').read_text('utf-8-sig')
        self.assertNotIn('reload-visual', assemble)
        definition = json.loads((ROOT / 'work/bf2-native/current-catalog-definition.json').read_text('utf-8-sig'))
        self.assertTrue(self.exception.isdisjoint({r['Group'] for r in definition['OwnedSites']}))
        coverage(self.required, self.active, self.active, self.exception)

    def test_presentation_exception_still_checks_two_real_calls_and_exact_edits(self):
        compact = re.sub(r'\s+', '', self.source)
        for token in ('0x7f5370', '0x61deb8', 'image[offset]==0xe8', 'targetOffset>=(int)Prop(catalog,"BaselineLength")', 'edits.Length==1', 'Prop(edits[0],"NewBytes")', 'Prop(edits[0],"OldBytes")'):
            self.assertIn(token, compact)
        self.assertIn('required presentation changed byte has exact unconditional edit', self.source)
        self.assertIn('RawOffset(image', compact)

    def test_removing_each_actual_required_group_is_rejected(self):
        self.assertGreater(len(self.active), 5)
        for group in self.active:
            with self.subTest(group=group), self.assertRaisesRegex(ValueError, 'missing actual'):
                coverage(self.required, self.active - {group}, self.active, self.exception)

    def test_exception_with_new_conditional_site_requires_review(self):
        with self.assertRaisesRegex(ValueError, 'requires review'):
            coverage(self.required, self.required, self.active, self.exception)

    def test_exception_with_declared_but_missing_emission_requires_review(self):
        with self.assertRaisesRegex(ValueError, 'requires review'):
            coverage(self.required, self.active, self.required, self.exception)


if __name__ == '__main__':
    unittest.main(verbosity=2)
