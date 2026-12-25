using System;
using System.Threading;
using System.Threading.Tasks;
using UnityEngine;

namespace ChallengeBoard
{
    /// <summary>Who is playing. Uses the BeatLeader sign-in if there is one, otherwise the Steam/Meta account the game runs on.</summary>
    internal class Session
    {
        private readonly BoardApi _api;
        private readonly Settings _settings;
        private readonly IPlatformUserModel _platform;
        private DateTime _loadedAt;
        private Task? _loading;

        public PlayerInfo? Player { get; private set; }
        public string? Problem { get; private set; }
        public bool SignedIn { get; private set; }
        public event Action? Changed;

        public Session(BoardApi api, Settings settings, IPlatformUserModel platform)
        {
            _api = api;
            _settings = settings;
            _platform = platform;
        }

        public Color Accent => Player != null && ColorUtility.TryParseHtmlString(Player.Color, out var c) ? c : new Color(0.34f, 1f, 0.2f);

        public Task Refresh(bool force = false)
        {
            if (_loading is { IsCompleted: false }) return _loading;
            if (!force && Player != null && DateTime.UtcNow - _loadedAt < TimeSpan.FromMinutes(1)) return Task.CompletedTask;
            return _loading = Load();
        }

        private async Task Load()
        {
            try
            {
                SignedIn = false;
                PlayerInfo? player = null;
                if (_settings.Token.Length > 0)
                {
                    var me = await _api.Me(_settings.Token, CancellationToken.None);
                    if (me.SignedIn) { SignedIn = true; player = me.Player; }
                    else _settings.Token = "";
                }
                if (player == null)
                {
                    var id = Player?.Id ?? 0;
                    if (id == 0)
                    {
                        var user = await _platform.GetUserInfo(CancellationToken.None);
                        id = (await _api.Resolve(user.platformUserId, CancellationToken.None)).Id;
                    }
                    player = await _api.Player(id, CancellationToken.None);
                }
                Player = player;
                Problem = null;
                _loadedAt = DateTime.UtcNow;
            }
            catch (Exception e)
            {
                Problem = e is BoardException ? e.Message : "Could not reach The Challenge Board";
                Plugin.Log.Warn($"Could not load your profile: {e.Message}");
            }
            Changed?.Invoke();
        }

        /// <summary>Opens the browser, shows a code, and waits for it to be approved there.</summary>
        public async Task<bool> SignIn(Action<string> status, CancellationToken ct)
        {
            var device = await _api.StartDevice(ct);
            Application.OpenURL(device.Url);
            status($"Approve code <b>{device.Code}</b> in your browser");
            for (var i = 0; i < 190; i++)
            {
                await Task.Delay(3000, ct);
                Me me;
                try { me = await _api.Me(device.Token, ct); } catch (Exception e) when (e is BoardException || e is System.Net.Http.HttpRequestException) { continue; }
                if (!me.SignedIn) continue;
                _settings.Token = device.Token;
                await Refresh(true);
                return true;
            }
            return false;
        }
    }
}
