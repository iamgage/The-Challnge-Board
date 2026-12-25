using System;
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

            if (_levels == null || !_levels.isActiveAndEnabled) return; // left the song list while waiting
            _levels.SelectLevel(level);
            // opens the song page even when a search or filter keeps the map out of the visible list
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
