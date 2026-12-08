using System.Diagnostics;
using System.Globalization;

namespace Builder;

internal sealed record BuildCommand(
    string Repository,
    string Distribution,
    int Jobs,
    bool BuildOnly,
    bool SkipApt,
    string Disc1,
    string TitleUpdate,
    string UpdateDir,
    string Disc2,
    string DlcDir,
    string OutputRoot,
    IReadOnlyDictionary<string, string> Advanced)
{
    public static string ScriptPath(string root) =>
        Path.Combine(root, "scripts", "Build-DeadSpace2-PS5.ps1");

    public ProcessStartInfo CreateProcess(string logPath)
    {
        var process = new ProcessStartInfo
        {
            FileName = "pwsh.exe",
            WorkingDirectory = Repository,
            UseShellExecute = false,
            // Keep the console available for WSL authentication. The script mirrors output to disk.
            CreateNoWindow = false
        };

        foreach (string argument in new[] { "-NoLogo", "-NoProfile", "-File", ScriptPath(Repository) })
            process.ArgumentList.Add(argument);

        Add("-RepoRoot", Repository);
        Add("-Distro", Distribution);
        Add("-Jobs", Jobs.ToString(CultureInfo.InvariantCulture));
        Add("-OutputRoot", OutputRoot);
        Add("-LogPath", logPath);

        if (BuildOnly)
            process.ArgumentList.Add("-BuildOnly");
        else
        {
            Add("-Disc1", Disc1);
            Add("-TitleUpdate", TitleUpdate);
            Add("-UpdateDir", UpdateDir);
            Add("-Disc2", Disc2);
        }
        Add("-DlcDir", DlcDir);

        if (SkipApt)
            process.ArgumentList.Add("-SkipApt");

        foreach (var (name, value) in Advanced)
            Add("-" + name, value);

        return process;

        void Add(string name, string value)
        {
            if (string.IsNullOrWhiteSpace(value))
                return;
            process.ArgumentList.Add(name);
            process.ArgumentList.Add(value);
        }
    }
}
