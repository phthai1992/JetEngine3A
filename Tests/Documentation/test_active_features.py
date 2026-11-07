"""Controls for mutable new features without unfreezing delivered feature history."""
import importlib.util
import pathlib
import unittest

spec=importlib.util.spec_from_file_location(
    'documentation_checker',pathlib.Path(__file__).with_name('verify-documentation.py'))
checker=importlib.util.module_from_spec(spec)
spec.loader.exec_module(checker)


class ActiveFeatureTests(unittest.TestCase):
    def test_delivered_features_remain_historical(self):
        self.assertTrue(checker.historical('specs/001-engine-entry-lifecycle/spec.md'))
        self.assertTrue(checker.historical('specs/013-level-centric-management/tasks.md'))

    def test_new_features_are_not_frozen_as_history(self):
        self.assertFalse(checker.historical('specs/014-playobject-components/spec.md'))
        self.assertFalse(checker.historical('specs/20261107-110000-next-feature/spec.md'))

    def test_navigation_is_not_historical(self):
        self.assertFalse(checker.historical('specs/README.md'))

    def test_active_selection_uses_existing_new_spec(self):
        data={'feature_directory':'specs/014-playobject-components'}
        self.assertEqual(checker.feature_selection_errors(data,checker.ROOT),[])

    def test_closed_feature_selection_is_stale(self):
        data={'feature_directory':'specs/013-level-centric-management'}
        self.assertIn('Stale local feature pointer selects closed historical content',
                      checker.feature_selection_errors(data,checker.ROOT))

    def test_resolved_alias_cannot_select_closed_feature(self):
        data={'feature_directory':'specs/../specs/013-level-centric-management'}
        self.assertTrue(checker.feature_selection_errors(data,checker.ROOT))

    def test_missing_spec_is_invalid(self):
        data={'feature_directory':'specs/nonexistent-documentation-control'}
        self.assertIn('Invalid local feature selection: selected spec.md does not exist',
                      checker.feature_selection_errors(data,checker.ROOT))

    def test_malformed_selection_is_invalid(self):
        for data in (None,[],{}, {'feature_directory':None},
                     {'feature_directory':42},{'feature_directory':'  '}):
            with self.subTest(data=data):
                self.assertTrue(checker.feature_selection_errors(data,checker.ROOT))


if __name__=='__main__':
    unittest.main()
