using System;
using System.Collections.Generic;
using System.Linq;
using System.Reflection;
using System.Threading.Tasks;
using HMUI;

namespace ChallengeBoard
{
    /// <summary>Selects an installed map in the game's song list, on the right difficulty.</summary>
    internal class MapJumper
    {
        private readonly LevelCollectionNavigationController _levels;
        private readonly LevelFilteringNavigationController _filter;
        private readonly PlayerDataModel _playerData;

        public MapJumper(LevelCollectionNavigationController levels, LevelFilteringNavigationController filter, PlayerDataModel playerData)
        {
            _levels = levels;
            _filter = filter;
            _playerData = playerData;
        }

        public async Task Open(MapInfo map)
        {
            var level = SongCore.Loader.GetLevelByHash(map.Hash.ToUpperInvariant()) ?? throw new BoardException("That map is not loaded yet. Try again in a moment.");
            if (!_levels.isActiveAndEnabled) throw new BoardException("Go back to the song list first");

            // the song page opens on the difficulty you picked last, so make that the ranked one
            foreach (var key in level.GetBeatmapKeys())
            {
                if (key.beatmapCharacteristic.serializedName != map.Mode || key.difficulty.ToString() != map.Diff) continue;
                _playerData.playerData.SetLastSelectedBeatmapCharacteristic(key.beatmapCharacteristic);
                _playerData.playerData.SetLastSelectedBeatmapDifficulty(key.difficulty);
                break;
            }

            try { if (ShowCustomLevels()) await Task.Delay(250); }
            catch (Exception e) { Plugin.Log.Warn($"Could not switch to Custom Levels: {e.Message}"); }

            // The game, or a sorting mod, can redraw the list just after this and land on another map.
            // Keep checking until ours has stayed open for a moment.
            var picks = 0;
            for (int i = 0, steady = 0; i < 20 && steady < 4; i++)
            {
                if (_levels == null || !_levels.isActiveAndEnabled) return; // left the song list while waiting
                if (picks > 0 && _levels.beatmapLevel?.levelID == level.levelID) steady++;
                else
                {
                    steady = 0;
                    if (++picks > 5) break;
                    Select(level);
                }
                await Task.Delay(150);
            }
            if (_levels != null && _levels.isActiveAndEnabled && _levels.beatmapLevel?.levelID != level.levelID)
                throw new BoardException("The song list was busy. Press Go to map again.");
        }

        private void Select(BeatmapLevel level)
        {
            // asking the list for a map that a search or filter is hiding can highlight a different one
            var table = Field(Field(_levels, "_levelCollectionViewController"), "_levelCollectionTableView");
            if (Field(table, "_beatmapLevels") is IEnumerable<BeatmapLevel> shown && shown.Any(l => l.levelID == level.levelID)) _levels.SelectLevel(level);
            // opens the song page even when the map is not in the visible list
            Call(_levels, "HandleLevelCollectionViewControllerDidSelectLevel", null, level);
        }

        /// <summary>Returns false when the list was already showing Custom Levels.</summary>
        private bool ShowCustomLevels()
        {
            const SelectLevelCategoryViewController.LevelCategory custom = SelectLevelCategoryViewController.LevelCategory.CustomSongs;
            var pack = SongCore.Loader.CustomLevelsPack;
            var changed = false;
            if (_filter.selectedLevelCategory != custom)
            {
                var categories = (SelectLevelCategoryViewController)Field(_filter, "_selectLevelCategoryViewController");
                var icons = (IconSegmentedControl)Field(categories, "_levelFilterCategoryIconSegmentedControl");
                var infos = (Array)Field(categories, "_levelCategoryInfos");
                var at = infos.Cast<object>().ToList().FindIndex(i => Equals(Field(i, "levelCategory"), custom));
                if (at < 0) return false;
                icons.SelectCellWithNumber(at);
                Call(categories, "LevelFilterCategoryIconSegmentedControlDidSelectCell", icons, at);
                changed = true;
            }
            if (pack != null && _filter.selectedBeatmapLevelPack != pack)
            {
                Call(_filter, "SelectAnnotatedBeatmapLevelCollection", pack);
                changed = true;
            }
            return changed;
        }

        // Some of these are private in the real game, so they are looked up by name
        private const BindingFlags Any = BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly;

        private static object Field(object target, string name)
        {
            for (var type = target.GetType(); type != null; type = type.BaseType)
                if (type.GetField(name, Any) is { } field) return field.GetValue(target);
            throw new MissingFieldException(target.GetType().Name, name);
        }

        private static void Call(object target, string name, params object?[] args)
        {
            for (var type = target.GetType(); type != null; type = type.BaseType)
            {
                var method = type.GetMethods(Any).FirstOrDefault(m => m.Name == name && m.GetParameters().Length == args.Length);
                if (method == null) continue;
                method.Invoke(target, args);
                return;
            }
            throw new MissingMethodException(target.GetType().Name, name);
        }
    }
}
