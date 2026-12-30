using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    // Godot's colors by name, by text and by number, each worked out as the code is built
    sealed partial class Lowerer
    {
        // GodotSharp's `Colors`, in hex as Godot has them (alpha is ff where it isn't written)
        const string GodotColorNames =
            "AliceBlue f0f8ff;AntiqueWhite faebd7;Aqua 00ffff;Aquamarine 7fffd4;Azure f0ffff;Beige f5f5dc;Bisque ffe4c4;" +
            "Black 000000;BlanchedAlmond ffebcd;Blue 0000ff;BlueViolet 8a2be2;Brown a52a2a;Burlywood deb887;CadetBlue 5f9ea0;" +
            "Chartreuse 7fff00;Chocolate d2691e;Coral ff7f50;CornflowerBlue 6495ed;Cornsilk fff8dc;Crimson dc143c;Cyan 00ffff;" +
            "DarkBlue 00008b;DarkCyan 008b8b;DarkGoldenrod b8860b;DarkGray a9a9a9;DarkGreen 006400;DarkKhaki bdb76b;" +
            "DarkMagenta 8b008b;DarkOliveGreen 556b2f;DarkOrange ff8c00;DarkOrchid 9932cc;DarkRed 8b0000;DarkSalmon e9967a;" +
            "DarkSeaGreen 8fbc8f;DarkSlateBlue 483d8b;DarkSlateGray 2f4f4f;DarkTurquoise 00ced1;DarkViolet 9400d3;" +
            "DeepPink ff1493;DeepSkyBlue 00bfff;DimGray 696969;DodgerBlue 1e90ff;Firebrick b22222;FloralWhite fffaf0;" +
            "ForestGreen 228b22;Fuchsia ff00ff;Gainsboro dcdcdc;GhostWhite f8f8ff;Gold ffd700;Goldenrod daa520;Gray bebebe;" +
            "Green 00ff00;GreenYellow adff2f;Honeydew f0fff0;HotPink ff69b4;IndianRed cd5c5c;Indigo 4b0082;Ivory fffff0;" +
            "Khaki f0e68c;Lavender e6e6fa;LavenderBlush fff0f5;LawnGreen 7cfc00;LemonChiffon fffacd;LightBlue add8e6;" +
            "LightCoral f08080;LightCyan e0ffff;LightGoldenrod fafad2;LightGray d3d3d3;LightGreen 90ee90;LightPink ffb6c1;" +
            "LightSalmon ffa07a;LightSeaGreen 20b2aa;LightSkyBlue 87cefa;LightSlateGray 778899;LightSteelBlue b0c4de;" +
            "LightYellow ffffe0;Lime 00ff00;LimeGreen 32cd32;Linen faf0e6;Magenta ff00ff;Maroon b03060;MediumAquamarine 66cdaa;" +
            "MediumBlue 0000cd;MediumOrchid ba55d3;MediumPurple 9370db;MediumSeaGreen 3cb371;MediumSlateBlue 7b68ee;" +
            "MediumSpringGreen 00fa9a;MediumTurquoise 48d1cc;MediumVioletRed c71585;MidnightBlue 191970;MintCream f5fffa;" +
            "MistyRose ffe4e1;Moccasin ffe4b5;NavajoWhite ffdead;NavyBlue 000080;OldLace fdf5e6;Olive 808000;OliveDrab 6b8e23;" +
            "Orange ffa500;OrangeRed ff4500;Orchid da70d6;PaleGoldenrod eee8aa;PaleGreen 98fb98;PaleTurquoise afeeee;" +
            "PaleVioletRed db7093;PapayaWhip ffefd5;PeachPuff ffdab9;Peru cd853f;Pink ffc0cb;Plum dda0dd;PowderBlue b0e0e6;" +
            "Purple a020f0;RebeccaPurple 663399;Red ff0000;RosyBrown bc8f8f;RoyalBlue 4169e1;SaddleBrown 8b4513;Salmon fa8072;" +
            "SandyBrown f4a460;SeaGreen 2e8b57;Seashell fff5ee;Sienna a0522d;Silver c0c0c0;SkyBlue 87ceeb;SlateBlue 6a5acd;" +
            "SlateGray 708090;Snow fffafa;SpringGreen 00ff7f;SteelBlue 4682b4;Tan d2b48c;Teal 008080;Thistle d8bfd8;" +
            "Tomato ff6347;Transparent ffffff00;Turquoise 40e0d0;Violet ee82ee;WebGray 808080;WebGreen 008000;WebMaroon 800000;" +
            "WebPurple 800080;Wheat f5deb3;White ffffff;WhiteSmoke f5f5f5;Yellow ffff00;YellowGreen 9acd32;";

        static readonly Lazy<Dictionary<string, string>> godotColors = new Lazy<Dictionary<string, string>>(() =>
            GodotColorNames.Split(new[] { ';' }, StringSplitOptions.RemoveEmptyEntries).Select(c => c.Split(' ')).ToDictionary(c => c[0], c => c[1], StringComparer.OrdinalIgnoreCase));

        // `Colors.Orange`
        static string GodotNamedColor(string name) => godotColors.Value.TryGetValue(name, out string hex) ? GodotHexColor(hex) : null;

        // `new Color("ff8800")` and `new Color("light blue")`, as GodotSharp reads them. Null where it is neither
        static string GodotTextColor(string text, string alpha = null)
        {
            string hex = text.StartsWith("#", StringComparison.Ordinal) ? text.Substring(1) : text;
            if (hex.Length is 3 or 4 or 6 or 8 && hex.All(Uri.IsHexDigit))
                return GodotHexColor(hex.Length < 6 ? string.Concat(hex.Select(c => new string(c, 2))) : hex, alpha);
            string name = new string(text.Where(c => !(c is ' ' or '-' or '_' or '\'' or '.')).ToArray());
            return godotColors.Value.TryGetValue(name, out string named) ? GodotHexColor(named, alpha) : null;
        }

        static string GodotHexColor(string hex, string alpha = null)
        {
            string Part(int at) => Number(byte.Parse(hex.Substring(at, 2), NumberStyles.HexNumber, CultureInfo.InvariantCulture) / 255f, true);
            return "Color(" + Part(0) + ", " + Part(2) + ", " + Part(4) + ", " + (alpha ?? (hex.Length < 8 ? "1" : Part(6))) + ")";
        }

        // `new Color(...)`: from numbers, another color with an alpha, text or one whole number
        string GodotColorCreated(BaseObjectCreationExpressionSyntax creation, IReadOnlyList<string> given)
        {
            var args = creation.ArgumentList?.Arguments ?? default;
            if (args.Count is 0 or > 2)
                return "Color(" + string.Join(", ", given.Count == 3 ? given.Append("1") : given) + ")";
            var from = args[0].Expression;
            var type = model.GetTypeInfo(from).Type;
            if (IsGodot(type) && type.Name == "Color")
                return Operand(from, given[0]) + ".WithAlpha(" + given[1] + ")";
            string alpha = args.Count == 2 ? given[1] : null;
            switch (model.GetConstantValue(from).Value)
            {
                case string text:
                    return GodotTextColor(text, alpha) ?? Refused(creation, $"`{text}` isn't a color. Write a name from `Colors`, or hex like `new Color(\"ff8800\")`.");
                case object whole when model.GetTypeInfo(from).ConvertedType?.SpecialType == Microsoft.CodeAnalysis.SpecialType.System_UInt64:
                    ulong wide = Convert.ToUInt64(whole, CultureInfo.InvariantCulture);
                    return "Color(" + string.Join(", ", new[] { 48, 32, 16, 0 }.Select(at => Number((wide >> at & 0xffff) / 65535f, true))) + ")";
                case object whole when !(whole is float or double or decimal):
                    return GodotHexColor(Convert.ToInt64(whole, CultureInfo.InvariantCulture).ToString("x8", CultureInfo.InvariantCulture));
            }
            return Refused(creation, "Simulated code makes a color from text or from one number only where that is a constant, like `new Color(\"ff8800\")`. Use `new Color(r, g, b)`.");
        }
    }
}
