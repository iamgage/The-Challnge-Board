using System;
using System.Linq;
using System.Net.Http;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;
using CSharpFunctionalExtensions;
using GuildSaber.Common.Services.BeatLeader.Models.StrongTypes;
using GuildSaber.CSharpClient;
using GuildSaber.CSharpClient.Routes.Guilds.Members.LevelStats;
using static GuildSaber.Api.Features.Guilds.Levels.Http.LevelResponses;
using static GuildSaber.Api.Features.Guilds.Levels.Playlists.Http.PlaylistRequests;

namespace ChallengeBoard.GuildSaberLink
{
    /// <summary>Everything the mod asks GuildSaber for directly. Answers are plain JSON (or null for "not there") so the mod needs none of these types.</summary>
    public static class Link
    {
        private static GuildSaberClient? _client;
        private static GuildSaberClient Client => _client ?? throw new InvalidOperationException("Open was not called");

        public static void Open(string userAgent)
        {
            var http = new HttpClient { BaseAddress = new Uri("https://api-dev.guildsaber.com/") };
            http.DefaultRequestHeaders.UserAgent.ParseAdd(userAgent);
            _client = new GuildSaberClient(http, new Uri("https://cdn-dev.guildsaber.com/"), null);
        }

        private static T Need<T>(Result<T> result) => result.IsSuccess ? result.Value : throw new HttpRequestException(result.Error);

        public static async Task<string?> FindPlayer(string beatLeaderId, CancellationToken ct)
        {
            var id = Need(BeatLeaderId.TryParse(beatLeaderId));
            var player = Need(await Client.Players.LookupPlayerIdByBeatLeaderIdAsync(id, ct).ConfigureAwait(false));
            return player == null ? null : JsonSerializer.Serialize(new { Id = player.Value.Value });
        }

        public static async Task<string?> Stats(int player, int context, CancellationToken ct)
        {
            var levelsTask = Client.LevelStats.GetByPlayerIdAsync(player, context, ct);
            var totalsTask = Client.ContextStats.GetByPlayerIdAsync(player, context, ct);
            var levels = Need(await levelsTask.ConfigureAwait(false)).OrderBy(x => x.Level.Order).ToArray();
            var totals = Need(await totalsTask.ConfigureAwait(false));
            if (levels.Length == 0 || totals == null) return null; // not in this guild
            var level = levels.GetGlobalLevel();
            var next = levels.Select(x => x.Level).OfType<Level.RankedMapListLevel>()
                .FirstOrDefault(x => x.CategoryId is null && x.TotalCount > 0 && x.Order < 100 && x.Order > (level?.Order ?? 0));
            return JsonSerializer.Serialize(new
            {
                Lvl = (int)(level?.Order ?? 0),
                Color = level == null ? null : Hex(level.Info.Color),
                Points = totals.Value.SimplePointsWithRank.Where(x => x.CategoryId is null).Select(x => x.Points).FirstOrDefault(),
                Passes = totals.Value.PassCountsWithRank.Where(x => x.CategoryId is null).Select(x => x.PassCount).FirstOrDefault(),
                Next = next == null ? null : new { Order = (int)next.Order, next.Info.Name, Color = Hex(next.Info.Color) }
            });
        }

        public static async Task<string?> Playlist(int level, int unpassedBy, CancellationToken ct)
        {
            var list = Need(unpassedBy > 0
                ? await Client.Playlists.GetByLevelIdAsync(level, PlaylistFilter.NoneWithPassedScores, new GuildSaber.Common.StrongTypes.PlayerId(unpassedBy), ct).ConfigureAwait(false)
                : await Client.Playlists.GetByLevelIdAsync(level, PlaylistFilter.None, null, ct).ConfigureAwait(false));
            return list == null ? null : JsonSerializer.Serialize(list.Value, Client.Playlists.JsonOptions);
        }

        // GuildSaber leaves some top levels black, which can't be read on a dark board
        private static string Hex(int color) => (color & 0xffffff) == 0 ? "#ffffff" : "#" + (color & 0xffffff).ToString("x6");
    }
}
