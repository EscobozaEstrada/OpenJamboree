import contextlib
import io
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from launcher import prepare


class VulkanPreviewSetupTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.data = Path(temp.name)
        self.game = self.data / 'game'
        self.receipt = self.game / prepare.VULKAN_PREVIEW_RECEIPT
        self.vk = self.receipt.parent
        self.source = self.data / 'external-copy'
        (self.source / 'exefs').mkdir(parents=True)
        (self.source / 'exefs' / 'main').touch()
        (self.source / 'romfs').mkdir()
        self.build = {'source': {'folder': str(self.source)}}
        self.version = '1.0.7-preview.21'

    def prepare(self, action, version=None):
        with contextlib.redirect_stdout(io.StringIO()):
            with patch.object(prepare, 'release', return_value=version or self.version):
                with patch.object(prepare, 'prepare_vulkan_shaders', side_effect=action) as shaders:
                    prepare.prepare_vulkan_preview(str(self.data), str(self.game), self.build)
                    return shaders

    def build_shaders(self, root, games, archives, scale):
        self.assertEqual(Path(root), self.source)
        self.assertEqual(Path(games), self.game)
        self.assertEqual(len(archives), len(set(archives)))
        for profile in prepare.VULKAN_SHADER_PROFILES.values():
            self.assertTrue(set(profile).issubset(archives))
        self.vk.mkdir(parents=True, exist_ok=True)
        (self.vk / 'CHAIN').write_text('current-chain\n', encoding='utf-8')

    def test_reuses_prepared_cache_until_version_or_chain_changes(self):
        self.prepare(self.build_shaders).assert_called_once()
        self.assertEqual(self.receipt.read_text().splitlines(), [self.version, 'current-chain'])
        self.prepare(self.build_shaders).assert_not_called()
        updated = '1.0.7-preview.22'
        self.prepare(self.build_shaders, version=updated).assert_called_once()
        (self.vk / 'CHAIN').write_text('different-chain\n', encoding='utf-8')
        self.prepare(self.build_shaders, version=updated).assert_called_once()
        (self.vk / 'CHAIN').unlink()
        self.prepare(self.build_shaders, version=updated).assert_called_once()

    def test_failed_translation_does_not_mark_cache_ready(self):
        def fail_after_writing_chain(*args):
            self.build_shaders(*args)
            raise SystemExit(1)

        with self.assertRaises(SystemExit):
            self.prepare(fail_after_writing_chain)
        self.assertFalse(self.receipt.exists())
        self.prepare(self.build_shaders).assert_called_once()

    def test_missing_game_copy_fails_without_translating(self):
        (self.source / 'romfs').rmdir()
        with patch.object(prepare, 'prepare_vulkan_shaders') as shaders:
            with contextlib.redirect_stdout(io.StringIO()) as output, self.assertRaises(SystemExit):
                prepare.prepare_vulkan_preview(str(self.data), str(self.game), self.build)
        shaders.assert_not_called()
        self.assertIn('Game files are missing', output.getvalue())


class VulkanPipelineSetupTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.game = Path(temp.name)
        self.history = self.game / (prepare.GAME + '_nvn') / 'vk' / 'pipelines-setup.tsv'
        self.profile = b'# OpenJamboree pipelines v1 10de-2805-006 256'
        self.first = b'C\t0000000000000001'
        self.second = b'C\t0000000000000002'
        self.third = b'C\t0000000000000003'

    def seed(self, name, *records, profile=None):
        path = self.game / name
        path.write_bytes(b'\r\n'.join([profile or self.profile, *records]) + b'\r\n')
        return path

    def test_merges_matching_histories_in_priority_order(self):
        first = self.seed('first.tsv', self.second, self.first)
        second = self.seed('second.tsv', self.first, self.third, self.second)
        with contextlib.redirect_stdout(io.StringIO()):
            prepare.install_pipeline_seed([first, second], self.game)
        self.assertEqual(self.history.read_bytes().splitlines(),
                         [self.profile, self.second, self.first, self.third])

    def test_failed_merge_preserves_installed_history(self):
        first = self.seed('first.tsv', self.first)
        different = self.seed('different.tsv', self.second,
                              profile=self.profile.replace(b'2805', b'2806'))
        malformed = self.seed('malformed.tsv', b'C\tbad-shader')
        with contextlib.redirect_stdout(io.StringIO()):
            prepare.install_pipeline_seed([first], self.game)
        for path, message in ((different, 'different renderer profiles'), (malformed, 'invalid pipeline')):
            with self.subTest(path=path), self.assertRaisesRegex(ValueError, message):
                prepare.install_pipeline_seed([first, path], self.game)
            self.assertEqual(self.history.read_bytes().splitlines(), [self.profile, self.first])

    def test_staging_does_not_compile_and_compile_reuses_installed_history(self):
        source = self.seed('first.tsv', self.first)
        with (contextlib.redirect_stdout(io.StringIO()),
              patch.object(prepare, 'run') as run,
              patch.object(prepare.subprocess, 'CREATE_NO_WINDOW', 0x08000000, create=True)):
            prepare.finish_pipeline_setup(self.game, [source], False)
            run.assert_not_called()
            prepare.finish_pipeline_setup(self.game, None, True)
        run.assert_called_once_with([str(self.game / (prepare.GAME + '.exe')),
                                     '--prepare-vulkan-pipeline-cache'],
                                    'Compiling Vulkan pipelines', creationflags=0x08000000)

    def test_compile_requires_a_local_history(self):
        with (contextlib.redirect_stdout(io.StringIO()) as output,
              patch.object(prepare, 'run') as run, self.assertRaises(SystemExit)):
            prepare.finish_pipeline_setup(self.game, None, True)
        run.assert_not_called()
        self.assertIn('Select a local history', output.getvalue())


if __name__ == '__main__':
    unittest.main()
