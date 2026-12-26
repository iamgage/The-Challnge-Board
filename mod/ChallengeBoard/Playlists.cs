using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text.RegularExpressions;
using System.Threading;
using System.Threading.Tasks;
using IPA.Utilities;
using Newtonsoft.Json.Linq;

namespace ChallengeBoard
{
    /// <summary>Saves level playlists into the game's Playlists folder.</summary>
    internal class Playlists
    {
        private readonly BoardApi _api;
        private readonly MapInstaller _maps;

        public Playlists(BoardApi api, MapInstaller maps)
        {
            _api = api;
            _maps = maps;
        }

        private static string Folder => Path.Combine(UnityGame.InstallPath, "Playlists");

        private static string FileFor(string guild, string category, LevelInfo level, bool unpassed)
        {
            var name = string.Join(" ", new[] { guild, category, level.Name, unpassed ? "not passed" : "" }.Where(s => s.Length > 0));
            return Path.Combine(Folder, Regex.Replace(name, "[^A-Za-z0-9]+", "-").Trim('-').ToLowerInvariant() + ".bplist");
        }

        public bool Has(string guild, string category, LevelInfo level, bool unpassed) => File.Exists(FileFor(guild, category, level, unpassed));

        /// <summary>Returns what to tell the player.</summary>
        public async Task<string> Save(string guild, string category, LevelInfo level, int unpassedBy)
        {
            var songs = await Write(guild, category, level, unpassedBy);
            if (songs.Count == 0) return unpassedBy > 0 ? $"You have passed every {level.Name} map" : $"{level.Name} has no maps yet";
            if (!Refresh()) return $"Saved {level.Name}. Install PlaylistManager to see it.";
            var missing = songs.Count(h => !_maps.Has(h));
            return missing == 0 ? $"Saved {level.Name}, you have all {songs.Count} maps" : $"Saved {level.Name}, {missing} of {songs.Count} maps to download";
        }

        /// <summary>Saves the full playlist of every level, one at a time. Levels you already saved are brought up to date.</summary>
        public async Task<string> SaveAll(string guild, string category, IReadOnlyList<LevelInfo> levels, Func<int, bool> step)
        {
            int saved = 0, failed = 0, inARow = 0;
            for (var i = 0; i < levels.Count && inARow < 3; i++)
            {
                if (!step(i + 1)) break;
                try
                {
                    await Write(guild, category, levels[i], 0);
                    saved++;
                    inARow = 0;
                }
                catch (Exception e)
                {
                    failed++;
                    inARow++;
                    Plugin.Log.Warn($"Could not save the {guild} {category} {levels[i].Name} playlist: {e.Message}");
                }
            }
            var seen = saved > 0 && Refresh(); // once at the end, because it reads every playlist again
            if (saved == 0) return "Could not get the playlists. Try again.";
            if (saved < levels.Count) return $"Saved {saved} of {levels.Count}. Press Get all for the rest.";
            return seen ? $"Saved all {saved} playlists" : $"Saved all {saved}. Install PlaylistManager to see them.";
        }

        private async Task<List<string>> Write(string guild, string category, LevelInfo level, int unpassedBy)
        {
            var text = await _api.Playlist(level.Id, unpassedBy, CancellationToken.None);
            var songs = (JObject.Parse(text)["songs"] as JArray)?.Select(s => (string?)s["hash"] ?? "").Where(h => h.Length > 0).Distinct().ToList() ?? new List<string>();
            if (songs.Count == 0) return songs;
            var file = FileFor(guild, category, level, unpassedBy > 0);
            await Task.Run(() =>
            {
                Directory.CreateDirectory(Folder);
                File.WriteAllText(file, text);
            });
            return songs;
        }

        // PlaylistManager is optional, so its library is looked up by name
        private static bool Refresh()
        {
            try
            {
                var type = AppDomain.CurrentDomain.GetAssemblies().FirstOrDefault(a => a.GetName().Name == "BeatSaberPlaylistsLib")?.GetType("BeatSaberPlaylistsLib.PlaylistManager");
                if (type == null) return false;
                var manager = type.GetProperty("DefaultManager", BindingFlags.Static | BindingFlags.Public)!.GetValue(null);
                type.GetMethod("RefreshPlaylists", BindingFlags.Instance | BindingFlags.Public)!.Invoke(manager, new object[] { true });
                return true;
            }
            catch (Exception e)
            {
                Plugin.Log.Warn($"Could not refresh the playlists: {e}");
                return false;
            }
        }
    }
}
