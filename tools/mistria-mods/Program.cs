// Installs Fields of Mistria mods into the game's assets.zip on the device, with the library of Mods of Mistria
// Installer (https://github.com/Garethp/Mods-of-Mistria-Installer, GPL-3.0).
//
//   mistriamods apply <game folder> <mods folder> [<saves folder>]
//
// Every run starts from assets.bak.zip, the game's own file, which the library keeps next to assets.zip. An empty mods
// folder therefore takes all mods out again. Prints "mod <tab> folder <tab> ok|skipped <tab> reason" for each mod;
// other lines are for the log. Exit codes: 0 done, 1 failed, 2 wrong arguments.
using Garethp.ModsOfMistriaInstallerLib;
using Garethp.ModsOfMistriaInstallerLib.Generator;
using Garethp.ModsOfMistriaInstallerLib.Tools;

if (args.Length is < 3 or > 4 || args[0] != "apply")
{
    Console.Error.WriteLine("usage: mistriamods apply <game folder> <mods folder> [<saves folder>]");
    return 2;
}

var (game, modsDir, saves) = (args[1], args[2], args.Length > 3 ? args[3] : null);
Logger.LogAdded += (_, e) => Console.WriteLine(e.Message);

static string OneLine(string s) => string.Join(" ", s.Split((char[])['\r', '\n', '\t'], StringSplitOptions.RemoveEmptyEntries));

try
{
    var mods = Directory.Exists(modsDir) ? MistriaLocator.GetMods(game, modsDir) : [];
    var usable = mods.Where(m => m.GetValidation().Status != ValidationStatus.Invalid).ToList();
    var installer = new ModInstaller(game, modsDir, saves);
    // The check needs the developer's compiler, which only runs on a PC.
    var result = installer.InstallMods(usable, (_, _) => { }, gateMode: CompileGateMode.Off,
        reportPhase: (mod, phase) => Console.WriteLine($"phase\t{OneLine(mod)}\t{OneLine(phase)}"));
    foreach (var mod in mods)
    {
        var skipped = result.Skipped.FirstOrDefault(s => s.Id == mod.GetId());
        var reasons = skipped is not null ? skipped.Reasons : usable.Contains(mod) ? [] : mod.GetValidation().Errors.Select(e => e.Message).ToList();
        var ok = skipped is null && usable.Contains(mod);
        Console.WriteLine($"mod\t{OneLine(mod.GetLocation())}\t{(ok ? "ok" : "skipped")}\t{OneLine(string.Join("; ", reasons))}");
    }
    return 0;
}
catch (Exception e)
{
    Console.Error.WriteLine(e);
    return 1;
}
