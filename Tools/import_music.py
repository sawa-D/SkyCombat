"""Imports the background music from Saved/BGM as /Game/Music/SW_Music. Run in the Unreal Editor (Python).

The music may not be passed on, so neither the file nor the asset is in Git. Without it the game is silent but works.
When changing the piece, also change MusicCredit in SkyCombatGameMode.h and the credit in docs/how-to-play.md.
"""
import glob
import os
import unreal

FOLDER = '/Game/Music'
NAME = 'SW_Music'


def build():
    source = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), 'BGM')
    files = sorted(glob.glob(os.path.join(source, '*.wav')))
    if len(files) != 1:
        raise RuntimeError('Expected one .wav in %s, found %d' % (source, len(files)))
    task = unreal.AssetImportTask()
    task.filename = files[0]
    task.destination_path = FOLDER
    task.destination_name = NAME
    task.automated = True
    task.replace_existing = True
    task.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    wave = unreal.load_asset('%s/%s' % (FOLDER, NAME))
    if not wave:
        raise RuntimeError('Import failed')
    wave.set_editor_property('looping', True)
    unreal.EditorAssetLibrary.save_loaded_asset(wave, False)
    unreal.log('Music imported: %.1f s' % wave.get_editor_property('duration'))


build()
