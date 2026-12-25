using System;
using System.Collections.Generic;
using System.Net.Http;
using System.Net.Http.Headers;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using Newtonsoft.Json;

namespace ChallengeBoard
{
    // Shapes of the website's /api answers
    internal class NextLevel { public int Order; public string Name = ""; public string Color = ""; }
    internal class PlayerInfo { public int Id; public string Name = ""; public int? Lvl; public string Color = "#8b93a7"; public int Rank; public int Passes; public NextLevel? Next; }
    internal class MapInfo { public int Id; public int? Lvl; public string Color = "#8b93a7"; public List<string> Cats = new(); public string Name = ""; public string Hash = ""; public string Diff = ""; public float Nps; public bool Review; }
    internal class ScoreRow { public int Rank; public int Id; public string Name = ""; public int? Lvl; public string Color = "#8b93a7"; public int Score; public float? Acc; public bool Fc; public int Miss; public string Mods = ""; public string Status = ""; }
    internal class ScorePage { public int Page; public int Pages; public int Total; public List<ScoreRow> Rows = new(); }
    internal class MapBoard { public bool Ranked; public MapInfo? Map; public ScorePage? Board; }
    internal class Pick : MapInfo { public int Chance; public string Kind = ""; public string Why = ""; }
    internal class PickList { public bool Ai; public string Summary = ""; public List<Pick> Picks = new(); }
    internal class Me { public bool SignedIn; public bool Oauth; public string? Name; public PlayerInfo? Player; }
    internal class Device { public string Code = ""; public string Token = ""; public string Url = ""; }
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
            _http.DefaultRequestHeaders.UserAgent.ParseAdd("ChallengeBoardMod/0.1.0");
        }

        public void Dispose() => _http.Dispose();

        private async Task<T> Send<T>(HttpMethod method, string path, string? token, CancellationToken ct)
        {
            using var req = new HttpRequestMessage(method, _settings.Server.TrimEnd('/') + "/api" + path);
            if (!string.IsNullOrEmpty(token)) req.Headers.Authorization = new AuthenticationHeaderValue("Bearer", token);
            if (method == HttpMethod.Post) req.Content = new StringContent("{}", Encoding.UTF8, "application/json");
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

        public Task<MapBoard> Map(string hash, string mode, string diff, int page, CancellationToken ct) => Send<MapBoard>(HttpMethod.Get,
            $"/mod/map?hash={Uri.EscapeDataString(hash)}&mode={Uri.EscapeDataString(mode)}&diff={diff}&page={page}", null, ct);
        public Task<PickList> Picks(int player, CancellationToken ct) => Send<PickList>(HttpMethod.Get, $"/suggest/{player}", null, ct);
        public Task<PlayerInfo> Player(int id, CancellationToken ct) => Send<PlayerInfo>(HttpMethod.Get, $"/player/{id}", null, ct);
        public Task<IdOnly> Resolve(string platformId, CancellationToken ct) => Send<IdOnly>(HttpMethod.Get, $"/resolve?bl={Uri.EscapeDataString(platformId)}", null, ct);
        public Task<Me> Me(string token, CancellationToken ct) => Send<Me>(HttpMethod.Get, "/me", token, ct);
        public Task<Device> StartDevice(CancellationToken ct) => Send<Device>(HttpMethod.Post, "/device/start", null, ct);
    }
}
