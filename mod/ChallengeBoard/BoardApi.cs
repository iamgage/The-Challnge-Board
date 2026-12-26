using System;
using System.Collections.Generic;
using System.Net.Http;
using System.Threading;
using System.Threading.Tasks;
using Newtonsoft.Json;

namespace ChallengeBoard
{
    // Shapes of the website's /api answers
    internal class NextLevel { public int Order; public string Name = ""; public string Color = ""; }
    internal class PlayerInfo { public int Id; public string Name = ""; public int? Lvl; public string Color = "#8b93a7"; public int Rank; public int Passes; public float Points; public bool Est; public NextLevel? Next; }
    internal class MapInfo { public int Id; public int? Lvl; public string Color = "#8b93a7"; public List<string> Cats = new(); public string Name = ""; public string Mapper = ""; public string Hash = ""; public string Mode = ""; public string Diff = ""; public float Nps; public bool Review; public float? MinAcc; }
    internal class ScoreRow { public int Rank; public int Id; public string Name = ""; public int? Lvl; public string Color = "#8b93a7"; public int Score; public float? Acc; public bool Fc; public int Miss; public string Mods = ""; public string Status = ""; public bool Cheese; public int? Cut; public long? At; public string? Bl; }
    internal class PlayerRow { public int Rank; public int Id; public string Name = ""; public int? Lvl; public string Color = "#8b93a7"; public int Passes; public float Points; }
    internal class PlayerPage { public int Page; public int Pages; public int Total; public List<PlayerRow> Players = new(); }
    internal class ScorePage { public int Page; public int Pages; public int Total; public List<ScoreRow> Rows = new(); }
    internal class MapBoard { public bool Ranked; public MapInfo? Map; public ScorePage? Board; public ScoreRow? Mine; public List<OtherGuild> Others = new(); }
    internal class OtherGuild { public int G; public string Small = ""; public int? Lvl; }
    internal class Category { public string Id = ""; public string Name = ""; }
    internal class GuildInfo { public int Id; public string Name = ""; public string Small = ""; public List<Category> Cats = new(); }
    internal class LevelInfo { public int Id; public int Order; public string Name = ""; public string Color = ""; public int Total; }
    internal class LevelList { public int Guild; public List<LevelInfo> Levels = new(); public Dictionary<string, List<LevelInfo>> CatLevels = new(); public List<GuildInfo> Guilds = new(); }
    internal class Pick : MapInfo { public int Chance; public string Kind = ""; public string Why = ""; }
    internal class PickList { public bool Ai; public string Summary = ""; public List<Pick> Picks = new(); }
    internal class LiveStats { public int Lvl; public string? Color; public float Points; public int Passes; public NextLevel? Next; }
    internal class IdOnly { public int Id; }
    internal class ApiError { public string Error = ""; }

    internal class BoardException : Exception { public BoardException(string message) : base(message) { } }

    internal class BoardApi : IDisposable
    {
        private readonly HttpClient _http = new() { Timeout = TimeSpan.FromSeconds(30) };
        private readonly Settings _settings;
        private readonly GuildSaberDirect _direct;
        private const string UserAgent = "ChallengeBoardMod/0.7.0";

        public BoardApi(Settings settings)
        {
            _settings = settings;
            _http.DefaultRequestHeaders.UserAgent.ParseAdd(UserAgent);
            _direct = new GuildSaberDirect(UserAgent + " (+https://github.com/iamgage/The-Challnge-Board)", s => Plugin.Log.Info(s));
        }

        public string Site => _settings.Server.TrimEnd('/');

        public int Guild => _settings.Guild;

        public void Dispose() => _http.Dispose();

        private async Task<T> Send<T>(string path, CancellationToken ct) =>
            JsonConvert.DeserializeObject<T>(await Text(path, ct)) ?? throw new BoardException("The board sent an empty answer");

        private async Task<string> Text(string path, CancellationToken ct)
        {
            path += (path.Contains("?") ? "&" : "?") + "g=" + Guild;
            using var req = new HttpRequestMessage(HttpMethod.Get, Site + "/api" + path);
            using var res = await _http.SendAsync(req, ct);
            var text = await res.Content.ReadAsStringAsync();
            if (!res.IsSuccessStatusCode)
            {
                string? message = null;
                try { message = JsonConvert.DeserializeObject<ApiError>(text)?.Error; } catch (JsonException) { }
                throw new BoardException(string.IsNullOrEmpty(message) ? "The board is not answering right now" : message!);
            }
            return text;
        }

        public Task<MapBoard> Map(string hash, string mode, string diff, int page, int me, CancellationToken ct) => Send<MapBoard>(
            $"/mod/map?hash={Uri.EscapeDataString(hash)}&mode={Uri.EscapeDataString(mode)}&diff={diff}&page={page}&me={me}", ct);
        public Task<LevelList> Levels(CancellationToken ct) => Send<LevelList>("/levels", ct);
        /// <summary>The guild's own playlist, straight from GuildSaber when it can be.</summary>
        public async Task<string> Playlist(int level, int unpassedBy, CancellationToken ct) =>
            (GuildSaberDirect.Covers(Guild) ? await _direct.Playlist(level, unpassedBy, ct) : null) ?? await SitePlaylist(level, unpassedBy, ct);
        private Task<string> SitePlaylist(int level, int unpassedBy, CancellationToken ct) => Text($"/level/{level}/playlist" + (unpassedBy > 0 ? $"?me={unpassedBy}" : ""), ct);
        public Task<PlayerPage> Players(string cat, int page, int size, CancellationToken ct) => Send<PlayerPage>($"/players?cat={cat}&page={page}&size={size}", ct);
        public Task<PickList> Picks(int player, string cat, IEnumerable<int> skip, CancellationToken ct) => Send<PickList>($"/suggest/{player}?cat={cat}&skip={string.Join(",", skip)}", ct);

        /// <summary>The website knows your rank in the guild. GuildSaber itself knows your level and passes this very second, so a new level shows right after a pass.</summary>
        public async Task<PlayerInfo> Player(int id, CancellationToken ct)
        {
            var live = GuildSaberDirect.Covers(Guild) ? _direct.Stats(id, Guild, ct) : Task.FromResult<string?>(null);
            var player = await Send<PlayerInfo>($"/player/{id}", ct);
            if (player.Est || await live is not { } text || JsonConvert.DeserializeObject<LiveStats>(text) is not { } now) return player;
            player.Lvl = now.Lvl;
            player.Color = now.Color ?? player.Color;
            player.Points = now.Points;
            player.Passes = now.Passes;
            player.Next = now.Next;
            return player;
        }

        public async Task<IdOnly> Resolve(string platformId, CancellationToken ct) =>
            await _direct.FindPlayer(platformId, ct) is { } text && JsonConvert.DeserializeObject<IdOnly>(text) is { Id: > 0 } found ? found : await SiteResolve(platformId, ct);
        private Task<IdOnly> SiteResolve(string platformId, CancellationToken ct) => Send<IdOnly>($"/resolve?bl={Uri.EscapeDataString(platformId)}", ct);
    }
}
