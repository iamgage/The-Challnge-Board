using System;
using System.IO;
using System.Reflection;
using System.Threading;
using System.Threading.Tasks;

namespace ChallengeBoard
{
    /// <summary>
    /// Talks to GuildSaber with GuildSaber's own client (see GuildSaberLink). It is an extra, never a must: when it can't load
    /// or GuildSaber doesn't answer, everything here returns null and the mod asks The Challenge Board's website instead.
    /// </summary>
    internal class GuildSaberDirect
    {
        public const string Resource = "ChallengeBoard.GuildSaberLink.dll";
        private static readonly TimeSpan Patience = TimeSpan.FromSeconds(8), Rest = TimeSpan.FromMinutes(5);

        private readonly Action<string> _log;
        private readonly string _userAgent;
        private readonly object _gate = new();
        private bool _tried;
        private DateTime _restUntil;
        private Func<string, CancellationToken, Task<string?>>? _find;
        private Func<int, int, CancellationToken, Task<string?>>? _stats, _playlist;

        public GuildSaberDirect(string userAgent, Action<string> log)
        {
            _userAgent = userAgent;
            _log = log;
        }

        /// <summary>The client only covers guilds on the new GuildSaber. There, a guild's main context has the guild's own number.</summary>
        public static bool Covers(int guild) => guild is 1 or 2;

        public Task<string?> FindPlayer(string beatLeaderId, CancellationToken ct) => Ask(t => _find!(beatLeaderId, t), ct);
        public Task<string?> Stats(int player, int guild, CancellationToken ct) => Ask(t => _stats!(player, guild, t), ct);
        public Task<string?> Playlist(int level, int unpassedBy, CancellationToken ct) => Ask(t => _playlist!(level, unpassedBy, t), ct);

        private bool Load()
        {
            lock (_gate)
            {
                if (_tried) return _playlist != null;
                _tried = true;
                try
                {
                    using var packed = typeof(GuildSaberDirect).Assembly.GetManifestResourceStream(Resource) ?? throw new FileNotFoundException("this build has no GuildSaber client");
                    using var copy = new MemoryStream();
                    packed.CopyTo(copy);
                    var link = Assembly.Load(copy.ToArray()).GetType("ChallengeBoard.GuildSaberLink.Link", true);
                    T Bind<T>(string name) where T : Delegate => (T)Delegate.CreateDelegate(typeof(T), link.GetMethod(name) ?? throw new MissingMethodException(name));
                    Bind<Action<string>>("Open")(_userAgent);
                    _find = Bind<Func<string, CancellationToken, Task<string?>>>("FindPlayer");
                    _stats = Bind<Func<int, int, CancellationToken, Task<string?>>>("Stats");
                    _playlist = Bind<Func<int, int, CancellationToken, Task<string?>>>("Playlist");
                    _log("GuildSaber client loaded");
                    return true;
                }
                catch (Exception e)
                {
                    _playlist = null;
                    _log($"GuildSaber client did not load, using the website instead: {e}");
                    return false;
                }
            }
        }

        private async Task<string?> Ask(Func<CancellationToken, Task<string?>> call, CancellationToken ct)
        {
            if (DateTime.UtcNow < _restUntil) return null;
            using var limit = CancellationTokenSource.CreateLinkedTokenSource(ct);
            limit.CancelAfter(Patience);
            try
            {
                // off the main thread, because unpacking the client the first time would make the game stutter
                return await Task.Run(() => Load() ? call(limit.Token) : Task.FromResult<string?>(null), limit.Token);
            }
            catch (OperationCanceledException) when (ct.IsCancellationRequested) { throw; }
            catch (Exception e)
            {
                _restUntil = DateTime.UtcNow + Rest;
                _log($"GuildSaber did not answer, using the website for a few minutes: {e.GetBaseException()}");
                return null;
            }
        }
    }
}
