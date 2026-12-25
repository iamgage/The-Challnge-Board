using System;
using System.Threading;
using System.Threading.Tasks;
using UnityEngine;

namespace ChallengeBoard
{
    /// <summary>Who is playing. Taken from the Steam or Meta account the game runs on, so there is nothing to sign in to.</summary>
    internal class Session
    {
        private const int Tries = 6;

        private readonly BoardApi _api;
        private readonly Settings _settings;
        private readonly IPlatformUserModel _platform;
        private DateTime _loadedAt, _levelUpAt;
        private Task? _loading;

        public PlayerInfo? Player { get; private set; }
        public string? Problem { get; private set; }
        public bool LevelUp => DateTime.UtcNow - _levelUpAt < TimeSpan.FromMinutes(2);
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

        /// <summary>Runs when the game starts. The platform or the network may not be ready yet, so it tries a few times.</summary>
        public async Task Start()
        {
            for (var i = 0; i < Tries && Player == null; i++)
            {
                if (i > 0) await Task.Delay(TimeSpan.FromSeconds(5 * i));
                await Refresh();
            }
        }

        private async Task Load()
        {
            try
            {
                var id = Player?.Id ?? 0;
                if (id == 0)
                {
                    var user = await _platform.GetUserInfo(CancellationToken.None);
                    if (string.IsNullOrEmpty(user?.platformUserId)) throw new BoardException("The game has not said who you are yet");
                    id = (await _api.Resolve(user!.platformUserId, CancellationToken.None)).Id;
                }
                var player = await _api.Player(id, CancellationToken.None);
                var level = player.Lvl ?? 0;
                if (_settings.LastLevel > 0 && level > _settings.LastLevel) _levelUpAt = DateTime.UtcNow;
                if (level > 0 && level != _settings.LastLevel) _settings.LastLevel = level;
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
    }
}
