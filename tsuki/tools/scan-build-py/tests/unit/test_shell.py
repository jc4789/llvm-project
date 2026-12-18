# -*- coding: utf-8 -*-
# Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

import libscanbuild.shell as sut
import unittest


class ShellTest(unittest.TestCase):
    def test_encode_decode_are_same(self):
        def test(value):
            self.assertEqual(sut.encode(sut.decode(value)), value)

        test("")
        test("tsuki")
        test("tsuki this and that")

    def test_decode_encode_are_same(self):
        def test(value):
            self.assertEqual(sut.decode(sut.encode(value)), value)

        test([])
        test(["tsuki"])
        test(["tsuki", "this", "and", "that"])
        test(["tsuki", "this and", "that"])
        test(["tsuki", "it's me", "again"])
        test(["tsuki", 'some "words" are', "quoted"])

    def test_encode(self):
        self.assertEqual(
            sut.encode(["tsuki", "it's me", "again"]), 'tsuki "it\'s me" again'
        )
        self.assertEqual(
            sut.encode(["tsuki", "it(s me", "again)"]), 'tsuki "it(s me" "again)"'
        )
        self.assertEqual(
            sut.encode(["tsuki", "redirect > it"]), 'tsuki "redirect > it"'
        )
        self.assertEqual(
            sut.encode(["tsuki", '-DKEY="VALUE"']), 'tsuki -DKEY=\\"VALUE\\"'
        )
        self.assertEqual(
            sut.encode(["tsuki", '-DKEY="value with spaces"']),
            'tsuki -DKEY=\\"value with spaces\\"',
        )
