import unittest
from windows_reader import select_module


def image(path='G:\\BF2\\BF2.exe', base=0x400000, size=0xF11000, name='BF2.exe'):
    return dict(name=name, path=path, base=base, size=size)


class ModuleSelectionTests(unittest.TestCase):
    def test_duplicate_records_do_not_create_ambiguity(self):
        first = image()
        duplicate = image(path='g:\\bf2\\bf2.EXE')
        self.assertEqual(select_module([first, duplicate], 'bf2.exe', process_image_path='G:\\BF2\\BF2.exe'), first)

    def test_same_basename_from_other_path_is_not_process_image(self):
        first = image()
        other = image(path='G:\\other\\BF2.exe', base=0x20000000)
        self.assertEqual(select_module([other, first], 'bf2.exe', process_image_path='G:\\BF2\\BF2.exe'), first)

    def test_different_mappings_are_still_rejected_with_details(self):
        with self.assertRaisesRegex(ValueError, 'base=0x400000.*base=0x20000000'):
            select_module([image(), image(base=0x20000000)], 'bf2.exe', process_image_path='G:\\BF2\\BF2.exe')

    def test_two_aidll_paths_are_not_arbitrarily_selected(self):
        rows = [image('G:\\BF2\\AIDLL.dll', 0x10000000, name='AIDLL.dll'),
                image('G:\\BF2\\BF2OE\\bin\\AIDLL.dll', 0x20000000, name='AIDLL.dll')]
        with self.assertRaisesRegex(ValueError, 'ambiguous loaded aidll.dll'):
            select_module(rows, 'aidll.dll')

    def test_missing_actual_executable_is_not_guessed(self):
        self.assertIsNone(select_module([image()], 'bf2.exe', process_image_path='G:\\other\\BF2.exe'))


if __name__ == '__main__':
    unittest.main()
