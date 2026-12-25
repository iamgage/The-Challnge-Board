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
    internal class PlayerInfo { public int Id; public string Name = ""; public int? Lvl; public string Color = "#8b93a7"; public int Rank; public int Passes; public float Points; public NextLevel? Next; }
    internal class MapInfo { public int Id; public int? Lvl; public string Color = "#8b93a7"; public List<string> Cats = new(); public string Name = ""; public string Mapper = ""; public string Hash = ""; public string Mode = ""; public string Diff = ""; public float Nps; public bool Review; public float? MinAcc; }
    internal class ScoreRow { public int Rank; public int Id; public string Name = ""; public int? Lvl; public string Color = "#8b93a7"; public int Score; public float? Acc; public bool Fc; public int Miss; public string Mods = ""; public string Status = ""; public bool Cheese; public int? Cut; public long? At; public string? Bl; }
    internal class PlayerRow { public int Rank; public int Id; public string Name = ""; public int? Lvl; public string Color = "#8b93a7"; public int Passes; public float Points; }
    internal class PlayerPage { public int Page; public int Pages; public int Total; public List<PlayerRow> Players = new(); }
    internal class ScorePage { public int Page; public int Pages; public int Total; public List<ScoreRow> Rows = new(); }
    internal class MapBoard { public bool Ranked; public MapInfo? Map; public ScorePage? Board; public ScoreRow? Mine; }
    internal class Pick : MapInfo { public int Chance; public string Kind = ""; public string Why = ""; }
    internal class PickList { public bool Ai; public string Summary = ""; public List<Pick> Picks = new(); }
    internal class IdOnly { public int Id; }
    internal class ApiError { public string Error = ""; }

    internal class BoardException : Exception { public BoardException(string message) : base(message) { } }

    internal class BoardApi : IDisposable
    {
        private readonly HttpClient _http = new() { Timeout = TimeSpan.FromSeconds(30) };
        private readonly Settings _settings;

        public BoardApi(Settings settings)
        {
            _settings = settings;
            _http.DefaultRequestHeaders.UserAgent.ParseAdd("ChallengeBoardMod/0.4.0");
        }

        public string Site => _settings.Server.TrimEnd('/');

        public void Dispose() => _http.Dispose();

        private async Task<T> Send<T>(string path, CancellationToken ct)
        {
            using var req = new HttpRequestMessage(HttpMethod.Get, Site + "/api" + path);
            using var res = await _http.SendAsync(req, ct);
            var text = await res.Content.ReadAsStringAsync();
            if (!res.IsSuccessStatusCode)
            {
                string? message = null;
                try { message = JsonConvert.DeserializeObject<ApiError>(text)?.Error; } catch (JsonException) { }
                throw new BoardException(string.IsNullOrEmpty(message) ? "The board is not answering right now" : message!);
            }
            return JsonConvert.DeserializeObject<T>(text) ?? throw new BoardException("The board sent an empty answer");
        }

        public Task<MapBoard> Map(string hash, string mode, string diff, int page, int me, CancellationToken ct) => Send<MapBoard>(
            $"/mod/map?hash={Uri.EscapeDataString(hash)}&mode={Uri.EscapeDataString(mode)}&diff={diff}&page={page}&me={me}", ct);
        public Task<PlayerPage> Players(string cat, int page, int size, CancellationToken ct) => Send<PlayerPage>($"/players?cat={cat}&page={page}&size={size}", ct);
        public Task<PickList> Picks(int player, string cat, IEnumerable<int> skip, CancellationToken ct) => Send<PickList>($"/suggest/{player}?cat={cat}&skip={string.Join(",", skip)}", ct);
        public Task<PlayerInfo> Player(int id, CancellationToken ct) => Send<PlayerInfo>($"/player/{id}", ct);
        public Task<IdOnly> Resolve(string platformId, CancellationToken ct) => Send<IdOnly>($"/resolve?bl={Uri.EscapeDataString(platformId)}", ct);
    }
}
