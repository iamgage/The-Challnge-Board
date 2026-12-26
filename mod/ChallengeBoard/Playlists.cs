using System;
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
            var text = await _api.Playlist(level.Id, unpassedBy, CancellationToken.None);
            var songs = (JObject.Parse(text)["songs"] as JArray)?.Select(s => (string?)s["hash"] ?? "").Where(h => h.Length > 0).Distinct().ToList();
            if (songs == null || songs.Count == 0) return unpassedBy > 0 ? $"You have passed every {level.Name} map" : $"{level.Name} has no maps yet";
            var file = FileFor(guild, category, level, unpassedBy > 0);
            await Task.Run(() =>
            {
                Directory.CreateDirectory(Folder);
                File.WriteAllText(file, text);
            });
            if (!Refresh()) return $"Saved {level.Name}. Install PlaylistManager to see it.";
            var missing = songs.Count(h => !_maps.Has(h));
            return missing == 0 ? $"Saved {level.Name}, you have all {songs.Count} maps" : $"Saved {level.Name}, {missing} of {songs.Count} maps to download";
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
