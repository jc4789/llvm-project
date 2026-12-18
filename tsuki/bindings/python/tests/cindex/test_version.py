import unittest
import re
from tsuki.cindex import Config


class TestTsukiVersion(unittest.TestCase):
    def test_get_version_format(self):
        conf = Config()
        version = conf.get_tsuki_version()

        self.assertRegex(version, r"tsuki version \d+\.\d+\.\d+")
