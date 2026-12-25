using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net.Http;
using System.Threading.Tasks;
using Newtonsoft.Json;

namespace ChallengeBoard
{
    /// <summary>Downloads a picked map from BeatSaver into CustomLevels.</summary>
    internal class MapInstaller
    {
        private class Beatmap { public string Id = ""; public List<Version> Versions = new(); }
        private class Version { public string Hash = ""; public string DownloadURL = ""; }

        private readonly HttpClient _http = new() { Timeout = TimeSpan.FromMinutes(2) };

        public MapInstaller() => _http.DefaultRequestHeaders.UserAgent.ParseAdd("ChallengeBoardMod/0.2.0");

        public bool Has(string hash) => SongCore.Collections.songWithHashPresent(hash.ToUpperInvariant());

        public async Task Install(MapInfo map)
        {
            var info = JsonConvert.DeserializeObject<Beatmap>(await _http.GetStringAsync("https://api.beatsaver.com/maps/hash/" + map.Hash));
            var version = info?.Versions.FirstOrDefault(v => string.Equals(v.Hash, map.Hash, StringComparison.OrdinalIgnoreCase));
            if (info == null || version == null) throw new BoardException("BeatSaver no longer has this version of the map");
            var bytes = await _http.GetByteArrayAsync(version.DownloadURL);

            var name = new string($"{info.Id} ({map.Name})".Where(c => !Path.GetInvalidFileNameChars().Contains(c)).ToArray()).Trim(' ', '.');
            var root = Path.GetFullPath(Path.Combine(CustomLevelPathHelper.customLevelsDirectoryPath, name));
            await Task.Run(() =>
            {
                Directory.CreateDirectory(root);
                using var zip = new ZipArchive(new MemoryStream(bytes), ZipArchiveMode.Read);
                foreach (var entry in zip.Entries.Where(e => e.Name.Length > 0))
                {
                    // flat file names only, so an archive can never write outside its own folder
                    var file = Path.GetFullPath(Path.Combine(root, Path.GetFileName(entry.Name)));
                    if (!file.StartsWith(root + Path.DirectorySeparatorChar, StringComparison.Ordinal)) continue;
                    using var from = entry.Open();
                    using var to = File.Create(file);
                    from.CopyTo(to);
                }
            });
            SongCore.Loader.Instance.RefreshSongs(false);
        }
    }
}
