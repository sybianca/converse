# SPDX-License-Identifier: AGPL-3.0-only
"""Exercise the release boundary locally. No credentials, network or CI required."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch
import zipfile

import reference as ref


class ReferenceTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.work = Path(tmp.name)
        for override in (patch.object(ref, 'WORK', self.work),
                         patch.dict(os.environ, RUNNER_OS='Linux', GITHUB_REPOSITORY='test/converse',
                                    GITHUB_SHA='abc', GITHUB_REF='refs/heads/main')):
            override.start()
            self.addCleanup(override.stop)

    def test_roundtrip(self):
        release = {}

        def github(args, **kwargs):
            if args[1] == 'api':
                if not release:
                    return subprocess.CompletedProcess(args, 1, '', 'Not Found (HTTP 404)')
                digest = hashlib.sha256(release['bytes']).hexdigest()
                asset = {'name': 'hosts.zip', 'digest': 'sha256:' + digest}
                return subprocess.CompletedProcess(args, 0, json.dumps({'assets': [asset]}), '')
            self.assertEqual(args[:2], ['gh', 'release'])
            if args[2] == 'create':
                self.assertIn('--prerelease', args)
                release['bytes'] = Path(args[4]).read_bytes()
            else:
                self.assertEqual(args[2], 'download')
                (self.work / 'hosts.zip').write_bytes(release['bytes'])
            return subprocess.CompletedProcess(args, 0)

        def produce(dest):
            (dest / 'host').write_bytes(b'host')

        with patch.object(subprocess, 'run', side_effect=github):
            ref.reference('hosts', 'key', self.work / 'a', ['host'], produce, True)
            ref.reference('hosts', 'key', self.work / 'b', ['host'], self.fail, False)
            self.assertEqual((self.work / 'b/host').read_bytes(), b'host')

    def test_read_only_miss_and_server_error_never_publish(self):
        for prepare, error in [(False, 'HTTP 404'), (True, 'HTTP 403'), (True, 'timeout')]:
            with patch.object(subprocess, 'run', return_value=subprocess.CompletedProcess([], 1, '', error)) as call:
                with self.assertRaises(RuntimeError):
                    ref.reference('hosts', 'key', self.work, ['host'], self.fail, prepare)
                self.assertEqual(call.call_count, 1)

    def test_reject_modified_asset(self):
        data = json.dumps({'assets': [{'name': 'hosts.zip', 'digest': 'sha256:wrong'}]})
        (self.work / 'hosts.zip').write_bytes(b'changed')
        with patch.object(subprocess, 'run', return_value=subprocess.CompletedProcess([], 0, data)):
            with self.assertRaisesRegex(ValueError, 'digest'):
                ref.reference('hosts', 'key', self.work, ['host'], self.fail, False)

    def test_reject_extra_files(self):
        archive = self.work / 'test.zip'
        with zipfile.ZipFile(archive, 'w') as f:
            f.writestr('host', b'ok')
            f.writestr('../other', b'unexpected')
        with self.assertRaises(ValueError):
            ref.unpack(archive, self.work, ['host'])
        self.assertFalse((self.work / 'host').exists())

    def test_host_invalidation(self):
        def keys(aide='juce', clap='clap'):
            return [ref.host_key(name, aide, clap, sources) for name, sources in ref.HOSTS.items()]
        original = keys()
        self.assertNotEqual(original[0], keys(clap='changed')[0])
        self.assertEqual(original[1], keys(clap='changed')[1])
        self.assertTrue(all(a != b for a, b in zip(original, keys(aide='changed'))))
        read = Path.read_bytes
        for path, changed in [('ui/Panel.cpp', []), ('engine/Engine.cpp', []),
                              ('tests/plugin/SessionHost.cpp', [1]),
                              ('engine/ParamTable.h', [1]), ('tests/plugin/ClapPorts.cpp', [0])]:
            with patch.object(Path, 'read_bytes', lambda p: b'edit' if str(p) == path else read(p)):
                self.assertEqual([i for i, key in enumerate(keys()) if key != original[i]], changed)

    def test_no_preparation_outside_main(self):
        with patch.dict(os.environ, GITHUB_REF='refs/heads/feature'):
            with self.assertRaisesRegex(RuntimeError, 'Only main'):
                ref.main(True)


if __name__ == '__main__':
    unittest.main()
