"""Native Windows builds must select Git Bash rather than the WSL launcher."""
import importlib.util
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[3]
spec = importlib.util.spec_from_file_location('win7_build_app', ROOT / 'compat/win7/build-app.py')
build = importlib.util.module_from_spec(spec)
spec.loader.exec_module(build)


class BuildAppTest(unittest.TestCase):
    def test_finds_git_bash_from_both_git_installation_paths(self):
        cache = ROOT / '.cache/win7/prepare-tests'
        cache.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=cache) as directory:
            root = Path(directory)
            (root / 'bin').mkdir()
            (root / 'bin/bash.exe').write_bytes(b'Git Bash fixture')
            for relative in ['cmd/git.exe', 'mingw64/bin/git.exe']:
                git = root / relative
                git.parent.mkdir(parents=True, exist_ok=True)
                git.touch()
                self.assertEqual(build.git_bash(git), root / 'bin/bash.exe')

    def test_missing_git_bash_fails_explicitly(self):
        with self.assertRaisesRegex(ValueError, 'Git for Windows Bash'):
            build.git_bash(ROOT / '.cache/no-git-installation/git.exe')

    def test_beta8_recovery_is_scoped_to_two_tests_on_the_tagged_commit(self):
        source = ROOT / '.cache/win7/csgclaw'
        with patch.object(build.subprocess, 'check_output', return_value='a' * 40) as git:
            build.prepare_release_tests(ROOT, source)
            git.assert_called_once()
        path = ROOT / 'compat/win7/patches/beta8-release-tests.patch'
        files = [line[6:] for line in path.read_text().splitlines() if line.startswith('+++ b/')]
        self.assertEqual(files, ['internal/api/computer_use_plan_test.go', 'internal/upgrade/platform_test.go'])
        revision = '843ee80f728ec836d63c4ab95f6f6666ae545a0c'
        with patch.dict('os.environ', GITHUB_SHA='b' * 40):
            with patch.object(build.subprocess, 'check_output', side_effect=[revision, path.read_bytes()]):
                with patch.object(build.subprocess, 'run') as run:
                    build.prepare_release_tests(ROOT, source)
                    self.assertEqual([call.args[0] for call in run.call_args_list],
                                     [['git', 'apply', '--check', '-'], ['git', 'apply', '-']])
            with patch.object(build.subprocess, 'check_output', side_effect=[revision, b'changed']):
                with self.assertRaisesRegex(ValueError, 'Unexpected beta.8'):
                    build.prepare_release_tests(ROOT, source)

    def test_web_validation_targets_win7_web_compatibility_and_typecheck(self):
        source = ROOT / '.cache/win7/csgclaw'
        commands = build.web_validation_commands(source, 'bash')
        web_pnpm = (source / 'scripts/web-pnpm.sh').as_posix()
        self.assertEqual(commands[0], ['bash', web_pnpm, 'exec', 'eslint', *build.WIN7_WEB_LINT_FILES])
        self.assertEqual(commands[1], ['bash', web_pnpm, 'typecheck'])
        self.assertEqual(commands[2], ['bash', web_pnpm, 'exec', 'vitest', 'run', *build.WIN7_WEB_TEST_FILES])
        self.assertFalse(any(cmd[-1] == 'check' for cmd in commands))
