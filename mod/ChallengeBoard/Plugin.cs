using System.Runtime.CompilerServices;
using ChallengeBoard.UI;
using IPA;
using IPA.Config.Stores;
using SiraUtil.Zenject;
using Zenject;
using Logger = IPA.Logging.Logger;

[assembly: InternalsVisibleTo(GeneratedStore.AssemblyVisibilityTarget)]

namespace ChallengeBoard
{
    internal class Settings
    {
        public virtual string Server { get; set; } = "https://challenge-board.gagecorduckstreams.workers.dev";
        /// <summary>The level you had last time, so the mod can tell when you level up.</summary>
        public virtual int LastLevel { get; set; }
        public virtual int LastLevelGuild { get; set; } = 1;
        /// <summary>GuildSaber's number for the guild shown on the board. 1 is Challenge Saber, 2 is BSCC. The older guilds start at 100, so Tech Saber is 104.</summary>
        public virtual int Guild { get; set; } = 1;
        /// <summary>Map ids you skipped on What to pass, newest last.</summary>
        public virtual string Skipped { get; set; } = "";
    }

    [Plugin(RuntimeOptions.SingleStartInit), NoEnableDisable]
    public class Plugin
    {
        internal static Logger Log { get; private set; } = null!;

        [Init]
        public Plugin(Logger logger, IPA.Config.Config config, Zenjector zenjector)
        {
            Log = logger;
            var settings = config.Generated<Settings>();
            zenjector.Install(Location.App, c =>
            {
                c.BindInstance(settings).AsSingle();
                c.BindInterfacesAndSelfTo<BoardApi>().AsSingle();
                c.Bind<Session>().AsSingle();
                c.Bind<MapInstaller>().AsSingle();
                c.Bind<Playlists>().AsSingle();
                c.BindInterfacesAndSelfTo<Pictures>().AsSingle();
            });
            zenjector.Install(Location.Menu, c =>
            {
                c.Bind<MapJumper>().AsSingle();
                c.Bind<BoardView>().FromNewComponentAsViewController().AsSingle();
                c.Bind<PanelView>().FromNewComponentAsViewController().AsSingle();
                c.BindInterfacesTo<ChallengeLeaderboard>().AsSingle();
            });
        }
    }
}
