"""Synthetic paired and ambiguous R173 HUD/Lens receipts."""
import unittest
from compare_reset_receipts import compare

HUD = ("hud_device/v1 session=10364_44 qpc=300 tid=7 device=0000abcd observation=2 "
       "stage=first_primary_draw ready=1 lost=0 fallbackSafe=1 quarantined=0 "
       "target=0000cafe viewport=1600x900 resetGeneration=unknown")


def event(stage, qpc, attempt, generation, hr=0):
    return (f"PID=10364 stage=lens_Reset_{stage} processStartFileTime=44 qpc={qpc} "
            f"tid=7 device=0000ABCD nativeDevice=00001111 deviceEpoch=4 generation={generation} "
            f"attempt={attempt} interval=41 nested=0 back=0000CAFE color=0000CAFE depth=0 "
            f"viewport=0,0,1600,900 hr=0x{hr:08x}")


class Receipts(unittest.TestCase):
    def setUp(self):
        self.start = event('request', 100, 1, 0, 1)
        self.end = event('return', 200, 1, 1)

    def pair(self, *lens, hud=HUD):
        return next(compare([hud], lens))['candidate']

    def test_depth_optional_and_both_addresses(self):
        for address in ('0000abcd', '00001111'):
            for method in ('Reset', 'ResetEx'):
                self.assertEqual(self.pair(self.start.replace('Reset', method), self.end.replace('Reset', method),
                                           hud=HUD.replace('0000abcd', address))['generation'], '1')

    def test_wrapper_device_identity(self):
        start = self.start + ' wrapperDevice=00002222'
        end = self.end + ' wrapperDevice=00002222'
        wrapped_hud = HUD.replace('device=0000abcd', 'device=00002222')
        self.assertEqual(self.pair(start, end, hud=wrapped_hud)['generation'], '1')
        self.assertIsNone(self.pair(start, end.replace('wrapperDevice=00002222', 'wrapperDevice=00003333')))
        self.assertIsNone(self.pair(start, self.end))

    def test_incomplete_failure_retry_and_focus_only(self):
        self.assertIsNone(self.pair())
        self.assertIsNone(self.pair(self.end))
        retry = event('request', 210, 2, 1)
        failed = event('return', 220, 2, 1, 0x8876086c)
        self.assertIsNone(self.pair(self.start, self.end, retry))
        self.assertIsNone(self.pair(self.start, self.end, retry, failed))
        result = self.pair(self.start, self.end, retry, failed, event('request', 230, 3, 1),
                           event('return', 240, 3, 2))
        self.assertEqual((result['generation'], result['attempt']), ('2', '3'))

    def test_ambiguous(self):
        for before, after in [('Epoch=4', 'Epoch=5'), ('tid=7', 'tid=8'), ('nested=0', 'nested=1'),
                              ('Time=44', 'Time=45'), ('PID=10364', 'PID=1'), ('qpc=200', 'qpc=300'),
                              ('color=0000CAFE', 'color=00000123'), ('1600,900', '800,600'),
                              ('hr=0x00000000', 'hr=0x00000001'), ('generation=1', 'generation=0')]:
            self.assertIsNone(self.pair(self.start, self.end.replace(before, after)), before)
        self.assertIsNone(self.pair(self.start, self.end, self.end))


if __name__ == '__main__':
    unittest.main()
