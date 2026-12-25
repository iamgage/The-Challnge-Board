using UnityEngine;

namespace ChallengeBoard.UI
{
    internal static class Theme
    {
        public static readonly Color Muted = new(0.6f, 0.64f, 0.73f);

        public static Color Parse(string? hex) => ColorUtility.TryParseHtmlString(hex ?? "", out var c) ? c : Muted;

        private static float Light(Color c) => 0.2126f * c.linear.r + 0.7152f * c.linear.g + 0.0722f * c.linear.b;

        /// <summary>Dark or white text, whichever reads better on the colour.</summary>
        public static Color Ink(Color background) => Light(background) > 0.2f ? new Color(0.06f, 0.07f, 0.11f) : Color.white;

        /// <summary>Lifts very dark level colours so they stay readable as text.</summary>
        public static Color Text(Color c) => Light(c) < 0.18f ? Color.Lerp(c, Color.white, 0.4f) : c;

        /// <summary>Player and song names are typed by other people, so stop them from adding text formatting.</summary>
        public static string Plain(string s) => s.Replace("<", "<\u200B");
    }
}
