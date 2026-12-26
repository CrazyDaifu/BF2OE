"""Mutation tests operate on copies only, including real registry and packed assets."""
import copy, hashlib, json, tempfile, unittest, zipfile
from pathlib import Path
import feature_relations as f

class Relations(unittest.TestCase):
    def setUp(self):
        self.manifest=f.read(f.ROOT/'build-tools/feature-relations.json')
    def test_real_source(self):
        self.assertEqual(f.check()['status'],'PASS')
    def test_missing_dependency(self):
        self.manifest['nodes']=[n for n in self.manifest['nodes'] if n['id']!='settings']
        with self.assertRaisesRegex(ValueError,'missing dependency'): f.graph(self.manifest)
    def test_wrong_interface(self):
        self.manifest['nodes'][0]['interface']='incompatible'
        with self.assertRaisesRegex(ValueError,'wrong interface'): f.graph(self.manifest)
    def test_optional_unused(self):
        self.manifest['nodes'][0]['requires']=[dict(id='unused-plugin',interface='1',optional=True)]
        f.graph(self.manifest)
    def test_order_cycle(self):
        self.manifest['nodes'][0]['after']=['host-catalog']
        next(n for n in self.manifest['nodes'] if n['id']=='host-catalog')['after'].append('settings')
        with self.assertRaisesRegex(ValueError,'order cycle'): f.graph(self.manifest)
    def test_exclusive_write(self):
        self.manifest['nodes'][1]['writes'].append('config-layout')
        with self.assertRaisesRegex(ValueError,'shared writer'): f.graph(self.manifest)
    def test_impact_known_consumers(self):
        result=f.impact(self.manifest,['work/bf2-native/settings-registry.json'])
        self.assertTrue({'settings','shared-hooks','posture','host-catalog'}<=set(result['affected']))
    def test_read_write_impact_cycle_is_not_order_cycle(self):
        nodes=self.manifest['nodes'][:2]
        for n in nodes: n['requires']=[]; n['after']=[]
        nodes[0]['reads']=['hook-ownership']; nodes[1]['reads']=['config-layout']
        self.manifest['nodes']=nodes
        self.manifest['fixtureBindings']=[]
        f.graph(self.manifest)
        result=f.impact(self.manifest,[nodes[1]['sources'][0]])
        self.assertEqual(set(result['affected']),{'settings','shared-hooks'})
    def test_assembler_impact(self):
        result=f.impact(self.manifest,['work/native/assemble.py'])
        self.assertTrue({'shared-hooks','host-catalog','posture','bot-lifecycle'} <= set(result['affected']))
    def test_recent_regression_impact(self):
        runtime=f.impact(self.manifest,['work/native/runtime.cpp'])
        self.assertTrue({'native-access','input-intent','posture'} <= set(runtime['affected']))
        self.assertIn('build-tools/test_495_sprint.py',runtime['tests'])
        ui=f.impact(self.manifest,['work/bf2-native/MainForm.cs'])
        self.assertIn('tests-495/Verify495Layout.cs',ui['tests'])
        copy=f.impact(self.manifest,['work/bf2-native/settings-registry.json'])
        self.assertIn('prerequisite-copy',copy['affected'])
        self.assertIn('tests-unified/Verify494.cs',copy['tests'])
    def test_equipment_ammo_profile_edges_and_impact(self):
        # Assert both typed dependency and data contract: redundant impact routes
        # must not mask a removed edge. This is a manifest regression, not a
        # source-guessing dependency detector.
        def assert_contract(manifest):
            nodes={n['id']:n for n in manifest['nodes']}
            parser=nodes['profile-parser']; policy=nodes['equipment-ammo-profile']; consumer=nodes['round-ammo']
            self.assertIn(dict(id='profile-parser',interface='profile-text-v2'),policy['requires'])
            self.assertIn(dict(id='equipment-ammo-profile',interface='equipment-ammo-policy-v1'),consumer['requires'])
            self.assertIn('parsed-profile',parser['writes'])
            self.assertIn('parsed-profile',policy['reads'])
            self.assertIn('resolved-equipment-chamber-policy',policy['writes'])
            self.assertIn('resolved-equipment-chamber-policy',consumer['reads'])
            for name in ('AmmoProfilePolicy.h','AmmoProfileResource.hpp','WeaponProfileParser.h'):
                result=f.impact(manifest,['work/native/action_core/'+name])
                self.assertTrue({'equipment-ammo-profile','round-ammo'} <= set(result['affected']),name)
                self.assertTrue({'tests-495/test_ammo_profile.py','tests-unified/run_round_ammo_classification_u493.py'} <= set(result['tests']),name)
        assert_contract(self.manifest)
        for node,key,value in (
            ('equipment-ammo-profile','requires',dict(id='profile-parser',interface='profile-text-v2')),
            ('round-ammo','requires',dict(id='equipment-ammo-profile',interface='equipment-ammo-policy-v1')),
            ('profile-parser','writes','parsed-profile'),
            ('equipment-ammo-profile','reads','parsed-profile'),
            ('equipment-ammo-profile','writes','resolved-equipment-chamber-policy'),
            ('round-ammo','reads','resolved-equipment-chamber-policy')):
            mutated=copy.deepcopy(self.manifest)
            next(n for n in mutated['nodes'] if n['id']==node)[key].remove(value)
            with self.subTest(node=node,key=key),self.assertRaises(AssertionError):
                assert_contract(mutated)

    def test_test_change_has_reverse_impact(self):
        result=f.impact(self.manifest,['build-tools/test_495_sprint.py'])
        self.assertTrue({'native-access','input-intent','posture'} <= set(result['affected']))
        self.assertEqual(result['reasons']['posture'][0]['kind'],'changed-test')
    def test_unmapped_is_visible_not_failure(self):
        result=f.impact(self.manifest,['docs/unrelated-note.md'])
        self.assertEqual(result['affected'],[])
        self.assertEqual(result['unmapped'],['docs/unrelated-note.md'])
    def test_path_normalization(self):
        result=f.impact(self.manifest,[r'.\work\bf2-native\MainForm.cs'])
        self.assertIn('feature-selection-ui',result['affected'])
        self.assertEqual(result['unmapped'],[])
    def test_missing_required_test(self):
        self.manifest['nodes'][0]['tests'].append('tests-495/does-not-exist.py')
        with self.assertRaisesRegex(ValueError,'missing registered tests'): f.graph(self.manifest,f.ROOT)
    def test_fixture_provider_signature_drift(self):
        with tempfile.TemporaryDirectory() as td:
            root=Path(td)
            binding=self.manifest['fixtureBindings'][0]
            for relative in [binding['provider'],binding['fixture']]:
                dest=root/relative;dest.parent.mkdir(parents=True,exist_ok=True)
                dest.write_bytes((f.ROOT/relative).read_bytes())
            f.fixture_bindings(self.manifest,root)
            fixture=root/binding['fixture']
            fixture.write_text(fixture.read_text().replace('static T field(void* p, int offset)', 'static T& field(void* p, int offset)'))
            with self.assertRaisesRegex(ValueError,'signature drift'): f.fixture_bindings(self.manifest,root)
    def test_legal_data_cycle_impact_reasons_terminate(self):
        minimal=copy.deepcopy(self.manifest)
        minimal['nodes']=minimal['nodes'][:2];minimal['fixtureBindings']=[]
        for n in minimal['nodes']:n['requires']=[];n['after']=[]
        minimal['nodes'][0]['reads']=['hook-ownership']
        minimal['nodes'][1]['reads']=['config-layout']
        f.graph(minimal)
        result=f.impact(minimal,['work/bf2-native/feature-contracts.json'])
        self.assertEqual(len(result['affected']),2)
        self.assertEqual(result['reasons']['settings'][0]['kind'],'shared-state')
    def test_resource_and_clock_boundaries(self):
        owner=f.impact(self.manifest,['work/native/action_core/ActionOwnerSession.h'])
        self.assertTrue({'action-owner','played-resource','round-ammo','presentation-clock'} <= set(owner['affected']))
        self.assertIn('production headers tested',owner['coverageNotes']['action-owner'])
        self.assertIn('tests-495/test_owner_lifecycle.py',owner['tests'])
        self.assertIn('tests-unified/run_round_ammo_classification_u493.py',owner['tests'])
        self.assertEqual(owner['reviewRequired'],[])
        self.assertIn('zoom-lod-shared',owner['affected'])
    def test_renderer_consumer_mapping(self):
        result=f.impact(self.manifest,['work/native/missing_texture_startup/missing_texture_startup.cpp'])
        self.assertIn('dynamic-crosshair',result['affected'])
        self.assertIn('tests-495/test_startup_dependency.py',result['tests'])
        self.assertIn('all consumers off',result['coverageNotes']['renderer-startup'])
    def test_conditional_group_owner_and_gate_mutations(self):
        source=f.ROOT/'work/bf2-native'
        registry=f.read(source/'settings-registry.json');contracts=f.read(source/'feature-contracts.json')
        f.shared_contracts(registry,contracts,self.manifest['reviewedConditionalGroups'])
        bad=copy.deepcopy(contracts);bad['Groups']['native-startup']['Owners'].remove('dynamic-crosshair')
        with self.assertRaisesRegex(ValueError,'conditional shared hook owner drift'):
            f.shared_contracts(registry,bad,['native-startup'])
        bad=copy.deepcopy(registry);row=next(r for r in bad['sharedDispatchExpressions'] if r['group']=='native-startup');row['currentCv90Expression']='true'
        with self.assertRaisesRegex(ValueError,'lost consumer guards'):
            f.shared_contracts(bad,contracts,['native-startup'])
        row['currentCv90Expression']='s.AimModeSwitch'
        with self.assertRaisesRegex(ValueError,'projection drift'):
            f.shared_contracts(bad,contracts,['native-startup'])
    def test_display_scope_is_not_unmapped(self):
        result=f.impact(self.manifest,['work/native/action_core/UnifiedDisplayScope.h'])
        self.assertEqual(result['unmapped'],[])
        self.assertIn('tests-unified/action_cache_boundaries/run_portable.py',result['tests'])
    def test_bare_owner_and_lod_mappings(self):
        result=f.impact(self.manifest,['work/native/action_core/ActionBareOwner.h'])
        self.assertIn('tests-495/test_owner_lifecycle.py',result['tests'])
        self.assertIn('tests-495/test_lod_shared_dependency.py',result['tests'])
        lod=f.impact(self.manifest,['work/native/action_core/SideZoomLod.h'])
        self.assertIn('zoom-lod-shared',lod['affected'])
        self.assertEqual(lod['unmapped'],[])
    def test_fixed_features_and_lod_policy_migration(self):
        source=f.ROOT/'work/bf2-native'
        registry=f.read(source/'settings-registry.json');contracts=f.read(source/'feature-contracts.json')
        result=f.fixed_contracts(registry,contracts)
        self.assertEqual(result['fields'],10)
        self.assertTrue({'modern-reload','weapon-visual','inspect','quick-fast','mcx-chamber'} <= set(result['groups']))
        self.assertIn('zoom-lod-shared',result['groups'])
        self.assertNotIn('radial-gestures',result['groups'])
        self.assertNotIn('presentation-shared',result['groups'])
        self.assertNotIn('zoom-lod-shared',self.manifest['reviewedConditionalGroups'])
        self.assertIn('native-startup',self.manifest['reviewedConditionalGroups'])
        bad=copy.deepcopy(registry);bad['fixedFeaturePolicy']['fields'].append({'key':'dynamic-crosshair.enabled','value':True})
        with self.assertRaisesRegex(ValueError,'approved fixed feature keys'):f.fixed_contracts(bad,contracts)
        bad=copy.deepcopy(registry);bad['fixedFeaturePolicy']['fields'][-1]={'key':'dynamic-crosshair.enabled','value':True}
        with self.assertRaisesRegex(ValueError,'approved fixed feature keys'):f.fixed_contracts(bad,contracts)
        bad=copy.deepcopy(registry);row=next(r for r in bad['sharedDispatchExpressions'] if r['group']=='zoom-lod-shared');row['sourceExpression']=row['fixedFeatureSourceExpression']='s.EquipmentLifecycleEnabled&&s.GenericHolsterEnabled'
        with self.assertRaisesRegex(ValueError,'requires an optional'):f.fixed_contracts(bad,contracts)
        bad=copy.deepcopy(registry);row=next(r for r in bad['sharedDispatchExpressions'] if r['group']=='zoom-lod-shared');row.pop('fixedFeatureSourceExpression')
        with self.assertRaisesRegex(ValueError,'not registered'):f.fixed_contracts(bad,contracts)
        bad=copy.deepcopy(registry);row=next(r for r in bad['sharedDispatchExpressions'] if r['group']=='zoom-lod-shared');row.pop('sourceExpression')
        with self.assertRaisesRegex(ValueError,'projection drift'):f.fixed_contracts(bad,contracts)
        bad=copy.deepcopy(contracts);bad['Groups']['zoom-lod-shared']['Owners']=[]
        with self.assertRaisesRegex(ValueError,'fixed shared hook owner drift'):f.fixed_contracts(registry,bad)
    def test_fixed_guard_does_not_force_optional_state(self):
        fixed={'AimModeSwitch':True,'MouseFix':1}
        before=fixed.copy()
        self.assertIs(f.fixed_guard_value('s.AimModeSwitch||(s.EquipmentLifecycleEnabled&&s.GenericHolsterEnabled)',fixed),True)
        self.assertIs(f.fixed_guard_value('s.AimModeSwitch&&s.EquipmentLifecycleEnabled',fixed),None)
        self.assertIs(f.fixed_guard_value('s.MouseFix==1',fixed),True)
        self.assertIs(f.fixed_guard_value('s.DynamicCrosshairEnabled',fixed),None)
        self.assertEqual(fixed,before)
        with self.assertRaises((ValueError,SyntaxError)):f.fixed_guard_value('__import__("os")',fixed)
    def test_fixed_read_write_sources_have_current_verifier(self):
        result=f.impact(self.manifest,['work/bf2-native/Host/Settings/Protocol/SettingsRecord.cs'])
        self.assertIn('fixed-feature-policy',result['affected'])
        self.assertIn('tests-unified/Verify494.cs',result['tests'])
        self.assertIn('tests-495/test_ui495_source.py',result['tests'])
    def test_preserved_layout_fingerprint(self):
        registry=f.reviewed_smoke_host_additions(f.read(f.ROOT/'work/bf2-native/settings-registry.json'))
        self.assertEqual(f.layout_digest(registry),self.manifest['preservedLayoutSHA256'])
        registry['reservedNativeSlots'][0]['offset']+=4
        self.assertNotEqual(f.layout_digest(registry),self.manifest['preservedLayoutSHA256'])
    def test_approved_native_tail_append(self):
        registry=f.reviewed_smoke_host_additions(f.read(f.ROOT/'work/bf2-native/settings-registry.json'))
        self.assertEqual(f.approved_layout_append(registry,self.manifest),30)
        self.assertEqual(registry['runtimeAbi'],dict(configVersion=144,configBytes=780,configWords=195))

    def test_hud_layout_renderer_and_crosshair_impact(self):
        nodes={n['id']:n for n in self.manifest['nodes']}
        hud=nodes['hud-widescreen']
        self.assertIn(dict(id='renderer-startup',interface='renderer-startup-v1'),hud['requires'])
        self.assertIn('renderer-attachment',hud['reads'])
        self.assertIn('hud-canvas-space',hud['writes'])
        self.assertIn('hud-canvas-space',nodes['dynamic-crosshair']['reads'])
        changed=f.impact(self.manifest,['work/native/widescreen_hud/layout_policy.hpp'])
        self.assertTrue({'hud-widescreen','dynamic-crosshair'}<=set(changed['affected']))
        self.assertIn('work/native/widescreen_hud/test_layout_policy.cpp',changed['tests'])
        self.assertIn('tests-495/test_startup_dependency.py',changed['tests'])

    def test_tail_append_preserves_prefix_even_with_updated_current_digest(self):
        original=f.read(f.ROOT/'work/bf2-native/settings-registry.json')
        added={row['stableKey'] for row in self.manifest['approvedLayoutAppend']['addedFields']}
        for kind in ('old-field','reserved-slot'):
            registry=copy.deepcopy(original);manifest=copy.deepcopy(self.manifest)
            if kind=='old-field':
                field=next(row for row in registry['fields'] if row['stableKey'] not in added and row['nativeEncoding'].get('offset') is not None)
                field['nativeEncoding']['member']+='Changed'
            else:
                registry['reservedNativeSlots'][0]['offset']+=4
            manifest['preservedLayoutSHA256']=f.layout_digest(registry)
            with self.subTest(kind=kind),self.assertRaisesRegex(ValueError,'pre-existing fields or reserved slots'):
                f.approved_layout_append(registry,manifest)

    def test_tail_append_rejects_slot_key_and_abi_mutations(self):
        original=f.read(f.ROOT/'work/bf2-native/settings-registry.json')
        key=self.manifest['approvedLayoutAppend']['addedFields'][0]['stableKey']
        for kind in ('slot','duplicate-reviewed-key','version','bytes','words'):
            registry=copy.deepcopy(original);manifest=copy.deepcopy(self.manifest)
            if kind=='slot':
                next(row for row in registry['fields'] if row['stableKey']==key)['nativeEncoding']['offset']+=4
            elif kind=='duplicate-reviewed-key':
                manifest['approvedLayoutAppend']['addedFields'].append(copy.deepcopy(manifest['approvedLayoutAppend']['addedFields'][0]))
            else:
                registry['runtimeAbi'][{'version':'configVersion','bytes':'configBytes','words':'configWords'}[kind]]+=1
            manifest['preservedLayoutSHA256']=f.layout_digest(registry)
            with self.subTest(kind=kind),self.assertRaises(ValueError):
                f.approved_layout_append(registry,manifest)

    def test_tail_append_rejects_duplicate_actual_key(self):
        registry=f.read(f.ROOT/'work/bf2-native/settings-registry.json')
        key=self.manifest['approvedLayoutAppend']['addedFields'][0]['stableKey']
        registry['fields'].append(copy.deepcopy(next(row for row in registry['fields'] if row['stableKey']==key)))
        manifest=copy.deepcopy(self.manifest);manifest['preservedLayoutSHA256']=f.layout_digest(registry)
        with self.assertRaises(ValueError):f.approved_layout_append(registry,manifest)

    def test_real_fields_and_wrong_field(self):
        src=f.ROOT/'work/bf2-native';r=f.read(src/'settings-registry.json');n=f.read(src/'native-config-generated.json');h=(f.ROOT/'work/native/runtime_config.generated.hpp').read_text()
        # Generate C# from the actual single registry in a private temporary work tree.
        with tempfile.TemporaryDirectory() as td:
            root=Path(td);s=root/'bf2-native';s.mkdir();(root/'native').mkdir();(root/'drop').mkdir();(root/'crawl').mkdir()
            for name in ['settings-registry.json','feature-contracts.json']:(s/name).write_bytes((src/name).read_bytes())
            generator=f.module(src/'generate_settings.py','test_settings_generator');generator.SRC=s;generator.generate(root/'out')
            cs=(root/'out/SettingsRegistry.g.cs').read_text(encoding='utf-8-sig');f.settings(r,n,h,cs)
            with self.assertRaisesRegex(ValueError,'C# wrong field'):f.settings(r,n,h,cs.replace('words[2]=','words[999]='))
        n['Offsets'][next(iter(n['Offsets']))]+=4
        with self.assertRaisesRegex(ValueError,'wrong generated field'):f.settings(r,n,h)
    def test_patch_actual_ranges_and_baseline(self):
        baseline=b'0123456789';cat=dict(BaselineLength=10,BaselineSHA256=hashlib.sha256(baseline).hexdigest(),OwnedSites=[dict(Group='one',Offset=2,Length=3,Patterns=[b'234'.hex()])],Conditional=[])
        f.patches(cat,baseline)
        actual=copy.deepcopy(cat);actual['Edits']=[dict(Offset=2,Before=f.base64.b64encode(b'234').decode(),After=f.base64.b64encode(b'abc').decode())]
        f.patches(actual,baseline)
        actual['Edits'][0]['Before']=f.base64.b64encode(b'xxx').decode()
        with self.assertRaisesRegex(ValueError,'actual edit baseline'):f.patches(actual,baseline)
        bad=copy.deepcopy(cat);bad['OwnedSites'].append(dict(Group='two',Offset=4,Length=2,Patterns=[b'45'.hex()]))
        with self.assertRaisesRegex(ValueError,'overlapping'):f.patches(bad,baseline)
        bad=copy.deepcopy(cat);bad['OwnedSites'][0]['Patterns']=['ffffff']
        with self.assertRaisesRegex(ValueError,'baseline mismatch'):f.patches(bad,baseline)
    def test_missing_real_resource(self):
        source=f.ROOT/'work/inputs/BF2OE.resources.zip'
        with tempfile.TemporaryDirectory() as td, zipfile.ZipFile(source) as original:
            omit=json.loads(original.read('meta/manifest.json'))['assets'][0]['path'];target=Path(td)/'bad.zip'
            with zipfile.ZipFile(target,'w') as out:
                for item in original.infolist():
                    if item.filename!=omit:out.writestr(item,original.read(item))
            with self.assertRaisesRegex(ValueError,'missing resource'):f.resources(target)

if __name__=='__main__':unittest.main(verbosity=2)
