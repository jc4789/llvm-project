import unittest
import unittest.mock
import sys
import os


def reset_import_and_get_fresh_config():
    # Reloads the tsuki.cindex module to reset any class-level state in Config.
    sys.modules.pop("tsuki.cindex", None)
    sys.modules.pop("tsuki", None)
    from tsuki.cindex import Config

    return Config()


class TestEnvironementVariable(unittest.TestCase):
    def test_working_libtsuki_library_file(self):
        ref_libtsuki_library_file = reset_import_and_get_fresh_config().get_filename()
        with unittest.mock.patch.dict(
            os.environ, {"LIBTSUKI_LIBRARY_FILE": ref_libtsuki_library_file}
        ):
            reset_import_and_get_fresh_config().lib

    @unittest.mock.patch.dict("os.environ", {"LIBTSUKI_LIBRARY_FILE": "/dev/null"})
    def test_non_working_libtsuki_library_file(self):
        config = reset_import_and_get_fresh_config()
        import tsuki.cindex

        with self.assertRaises(tsuki.cindex.LibtsukiError):
            config.lib

    def test_working_libtsuki_library_path(self):
        # Get adequate libtsuki path
        ref_libtsuki_library_file = reset_import_and_get_fresh_config().get_filename()
        ref_libtsuki_library_path, filename = os.path.split(ref_libtsuki_library_file)
        filename_root, filename_ext = os.path.splitext(filename)

        # Config only recognizes the default libtsuki filename.
        # If LIBTSUKI_LIBRARY_FILE points to a non-standard name, skip this test.

        if not (
            filename_root == "libtsuki" and filename_ext in (".so", ".dll", ".dylib")
        ):
            self.skipTest(f"Skipping because {filename} is not a default libtsuki name")

        with unittest.mock.patch.dict(
            os.environ, {"LIBTSUKI_LIBRARY_PATH": ref_libtsuki_library_path}
        ):
            # Remove LIBTSUKI_LIBRARY_FILE to avoid it taking precedence if set by the user
            # Need to be in the mocked environement
            os.environ.pop("LIBTSUKI_LIBRARY_FILE", None)
            reset_import_and_get_fresh_config().lib

    @unittest.mock.patch.dict("os.environ", {"LIBTSUKI_LIBRARY_PATH": "not_a_real_dir"})
    def test_non_working_libtsuki_library_path(self):
        # Remove LIBTSUKI_LIBRARY_FILE to avoid it taking precedence if set by the user
        os.environ.pop("LIBTSUKI_LIBRARY_FILE", None)

        config = reset_import_and_get_fresh_config()
        import tsuki.cindex

        with self.assertRaises(tsuki.cindex.LibtsukiError):
            config.lib
