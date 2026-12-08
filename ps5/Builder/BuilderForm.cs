using System.ComponentModel;
using System.Diagnostics;
using System.Text;
using System.Text.RegularExpressions;

namespace Builder;

internal sealed class BuilderForm : Form
{
    private readonly TextBox repository = new();
    private readonly TextBox distribution = new() { Text = "Ubuntu-24.04" };
    private readonly TextBox disc1 = new();
    private readonly TextBox titleUpdate = new() { PlaceholderText = "default.xexp (ou use a pasta de updates)" };
    private readonly TextBox updateDir = new() { PlaceholderText = "Pasta com os pacotes TU_… do Title Update 2" };
    private readonly TextBox disc2 = new();
    private readonly TextBox dlcDir = new() { PlaceholderText = "Opcional: pasta com os pacotes de DLC" };
    private readonly TextBox outputRoot = new() { PlaceholderText = "build/ps5-package no repositório" };
    private readonly NumericUpDown jobs = new() { Minimum = 1, Maximum = 1024 };
    private readonly CheckBox buildOnly = new() { Text = "Compilar sem mídia (-BuildOnly)", AutoSize = true, Checked = true };
    private readonly CheckBox skipApt = new() { Text = "Pular instalação de pacotes APT", AutoSize = true };
    private readonly Dictionary<string, TextBox> advanced = new();
    private readonly List<Control> mediaControls = new();
    private readonly TabControl options = new() { Dock = DockStyle.Fill };
    private readonly RichTextBox log = new()
    {
        Dock = DockStyle.Fill,
        ReadOnly = true,
        WordWrap = false,
        DetectUrls = false,
        BackColor = Color.FromArgb(10, 22, 21),
        ForeColor = Color.FromArgb(220, 244, 240),
        Font = new Font("Consolas", 10)
    };
    private readonly Label status = new() { AutoSize = true, Text = "Pronto" };
    private readonly ProgressBar progress = new() { Width = 160, Height = 18, Visible = false };
    private string currentStep = "";
    private string pendingLine = "";
    private readonly Button start = new() { Text = "Iniciar build", AutoSize = true };
    private readonly Button openOutput = new() { Text = "Abrir pasta do título", AutoSize = true, Enabled = false };
    private readonly Button openLog = new() { Text = "Abrir log", AutoSize = true, Enabled = false };
    private readonly Button openDlc = new() { Text = "Abrir pasta do DLC", AutoSize = true, Enabled = false };
    private string? outputPath;
    private string? dlcPath;
    private string? logPath;
    private bool running;

    public BuilderForm()
    {
        Text = "Dead Space 2 Recomp • PS5 Builder";
        StartPosition = FormStartPosition.CenterScreen;
        AutoScaleMode = AutoScaleMode.Dpi;
        ClientSize = new Size(960, 820);
        MinimumSize = new Size(800, 700);
        repository.Text = FindRepository();
        jobs.Value = Math.Clamp(Environment.ProcessorCount - 2, 1, 6);

        if (SystemInformation.HighContrast)
        {
            log.BackColor = SystemColors.Window;
            log.ForeColor = SystemColors.WindowText;
        }

        AddBuildTab();
        AddDependenciesTab();

        var actions = new FlowLayoutPanel { Dock = DockStyle.Fill, AutoSize = true, WrapContents = false };
        actions.Controls.AddRange([start, openOutput, openDlc, openLog]);
        progress.Margin = new Padding(12, 8, 0, 0);
        status.Margin = new Padding(12, 9, 0, 0);
        actions.Controls.Add(progress);
        actions.Controls.Add(status);

        var layout = new TableLayoutPanel { Dock = DockStyle.Fill, Padding = new Padding(14), ColumnCount = 1 };
        layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        layout.RowStyles.Add(new RowStyle(SizeType.Percent, 62));
        layout.RowStyles.Add(new RowStyle(SizeType.Percent, 38));
        layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        layout.Controls.Add(new Label
        {
            Text = "PS5 Builder",
            AutoSize = true,
            Font = new Font(Font.FontFamily, 19, FontStyle.Bold),
            Margin = new Padding(0, 0, 0, 10)
        }, 0, 0);
        layout.Controls.Add(options, 0, 1);
        layout.Controls.Add(log, 0, 2);
        layout.Controls.Add(actions, 0, 3);
        Controls.Add(layout);

        buildOnly.CheckedChanged += (_, _) => UpdateMediaControls();
        start.Click += async (_, _) => await RunBuildAsync();
        openOutput.Click += (_, _) => OpenPath(outputPath);
        openLog.Click += (_, _) => OpenPath(logPath);
        openDlc.Click += (_, _) => OpenPath(dlcPath);
        UpdateMediaControls();
    }

    private void AddBuildTab()
    {
        var fields = CreateTab("Build");
        AddRow(fields, "Repositório", repository, FolderButton(repository));
        AddRow(fields, "Distribuição WSL", distribution);
        AddRow(fields, "Tarefas paralelas", jobs);
        AddRow(fields, "Pasta de saída", outputRoot, FolderButton(outputRoot));
        // Above the media fields: while it is checked they are disabled, so it must stay in view.
        AddRow(fields, "Modo de build", buildOnly);
        AddRow(fields, "Disco 1", disc1, FileButton(disc1, "Imagem ISO|*.iso"), FolderButton(disc1));
        AddRow(fields, "Title Update 2", titleUpdate, FileButton(titleUpdate, "Atualização XEXP|*.xexp"));
        AddRow(fields, "Pasta de updates", updateDir, FolderButton(updateDir));
        AddRow(fields, "Disco 2 (opcional)", disc2, FileButton(disc2, "Imagem ISO|*.iso"), FolderButton(disc2));
        AddRow(fields, "Pasta de DLC", dlcDir, FolderButton(dlcDir));
    }

    private void AddDependenciesTab()
    {
        var fields = CreateTab("Dependências");
        AddRow(fields, "Dependências do WSL", skipApt);
        foreach (var (label, parameter) in new[]
        {
            ("PS5_PayloadSDK", "PayloadSdk"),
            ("Checkout PS5_Vulkan", "Ps5Vulkan"),
            ("Código-fonte ReXGlue", "RexGlueSource"),
            ("ReXGlue instalado", "RexGluePrefix"),
            ("Arquivo RADV", "RadvArchive"),
            ("Clang do host", "HostClang"),
            ("Cache de dependências", "DepsCache")
        })
        {
            var field = new TextBox { PlaceholderText = "Automático" };
            advanced.Add(parameter, field);
            var browse = parameter switch
            {
                "RadvArchive" => FileButton(field, "Arquivo estático|*.a"),
                "HostClang" => FileButton(field, "Todos os arquivos|*.*"),
                _ => FolderButton(field)
            };
            AddRow(fields, label, field, browse);
        }
    }

    private TableLayoutPanel CreateTab(string title)
    {
        var page = new TabPage(title) { AutoScroll = true, Padding = new Padding(8) };
        var fields = new TableLayoutPanel
        {
            Dock = DockStyle.Top,
            AutoSize = true,
            AutoSizeMode = AutoSizeMode.GrowAndShrink,
            ColumnCount = 4
        };
        fields.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 165));
        fields.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        fields.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        fields.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        page.Controls.Add(fields);
        options.TabPages.Add(page);
        return fields;
    }

    private void AddRow(TableLayoutPanel fields, string label, Control input, params Button[] buttons)
    {
        int row = fields.RowCount++;
        fields.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        fields.Controls.Add(new Label { Text = label, Anchor = AnchorStyles.Left, AutoSize = true }, 0, row);
        input.AccessibleName = label;
        input.Anchor = input is TextBox
            ? AnchorStyles.Left | AnchorStyles.Right
            : AnchorStyles.Left;
        fields.Controls.Add(input, 1, row);
        if (buttons.Length == 0)
            fields.SetColumnSpan(input, 3);
        for (int index = 0; index < buttons.Length; index++)
        {
            buttons[index].AccessibleName = label + " · " + buttons[index].Text;
            fields.Controls.Add(buttons[index], index + 2, row);
        }
        if (input == disc1 || input == disc2 || input == titleUpdate || input == updateDir)
        {
            mediaControls.Add(input);
            mediaControls.AddRange(buttons);
        }
    }

    private Button FolderButton(TextBox target)
    {
        var button = new Button { Text = "Pasta…", AutoSize = true };
        button.Click += (_, _) =>
        {
            using var dialog = new FolderBrowserDialog();
            if (Directory.Exists(target.Text))
                dialog.InitialDirectory = target.Text;
            if (dialog.ShowDialog(this) == DialogResult.OK)
                target.Text = dialog.SelectedPath;
        };
        return button;
    }

    private Button FileButton(TextBox target, string filter)
    {
        var button = new Button { Text = "Arquivo…", AutoSize = true };
        button.Click += (_, _) =>
        {
            using var dialog = new OpenFileDialog { Filter = filter, CheckFileExists = true };
            if (File.Exists(target.Text))
                dialog.FileName = target.Text;
            if (dialog.ShowDialog(this) == DialogResult.OK)
                target.Text = dialog.FileName;
        };
        return button;
    }

    private void UpdateMediaControls()
    {
        foreach (var control in mediaControls)
            control.Enabled = !buildOnly.Checked;
    }

    private static string FindRepository()
    {
        foreach (string startPath in new[] { Environment.CurrentDirectory, AppContext.BaseDirectory })
        {
            for (var folder = new DirectoryInfo(startPath); folder is not null; folder = folder.Parent)
            {
                if (File.Exists(BuildCommand.ScriptPath(folder.FullName)))
                    return folder.FullName;
            }
        }
        return "";
    }

    private BuildCommand ReadCommand()
    {
        string repo = repository.Text.Trim();
        if (!Path.IsPathFullyQualified(repo) || !File.Exists(BuildCommand.ScriptPath(repo)))
            throw new InvalidOperationException("Selecione a pasta do repositório que contém scripts\\Build-DeadSpace2-PS5.ps1.");

        if (!buildOnly.Checked)
        {
            if (string.IsNullOrWhiteSpace(disc1.Text))
                throw new InvalidOperationException("Informe o Disco 1.");
            if (string.IsNullOrWhiteSpace(titleUpdate.Text) == string.IsNullOrWhiteSpace(updateDir.Text))
                throw new InvalidOperationException(
                    "Informe o arquivo default.xexp do Title Update 2 ou a pasta de updates, não os dois.");
        }

        var custom = advanced.ToDictionary(field => field.Key, field => field.Value.Text.Trim());
        if (custom["RexGlueSource"].Length > 0 && custom["RexGluePrefix"].Length > 0)
            throw new InvalidOperationException("Escolha o código-fonte do ReXGlue ou um prefixo já instalado.");

        return new BuildCommand(repo, distribution.Text.Trim(), (int)jobs.Value, buildOnly.Checked,
            skipApt.Checked, disc1.Text.Trim(), titleUpdate.Text.Trim(), updateDir.Text.Trim(), disc2.Text.Trim(),
            dlcDir.Text.Trim(), outputRoot.Text.Trim(), custom);
    }

    private async Task RunBuildAsync()
    {
        try
        {
            var command = ReadCommand();
            string logDirectory = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                "DeadSpace2Ps5Builder", "Logs");
            Directory.CreateDirectory(logDirectory);
            logPath = Path.Combine(logDirectory, $"build-{DateTime.UtcNow:yyyyMMdd-HHmmss}-{Guid.NewGuid():N}.log");

            using (File.Create(logPath)) { }
            using var logStream = new FileStream(logPath, FileMode.Open, FileAccess.Read, FileShare.ReadWrite);
            using var reader = new StreamReader(logStream, Encoding.UTF8);
            using var process = Process.Start(command.CreateProcess(logPath))
                ?? throw new InvalidOperationException("O PowerShell não pôde ser iniciado.");

            outputPath = null;
            dlcPath = null;
            log.Clear();
            openOutput.Enabled = false;
            openDlc.Enabled = false;
            openLog.Enabled = true;
            running = true;
            start.Enabled = false;
            options.Enabled = false;
            status.Text = "Em execução. Se o sudo pedir senha, use o terminal do build.";
            currentStep = "";
            pendingLine = "";
            progress.Visible = false;

            Task exit = process.WaitForExitAsync();
            while (!exit.IsCompleted)
            {
                AppendLog(reader.ReadToEnd());
                await Task.WhenAny(exit, Task.Delay(250));
            }

            await exit;
            AppendLog(reader.ReadToEnd());
            progress.Visible = false;

            if (process.ExitCode == 0)
            {
                var lines = File.ReadAllLines(logPath);
                outputPath = LastValue(lines, "No Windows: ");
                dlcPath = LastValue(lines, "DLC no Windows: ");
                openOutput.Enabled = Directory.Exists(outputPath);
                openDlc.Enabled = Directory.Exists(dlcPath);
                status.Text = "Build concluído";
            }
            else
            {
                status.Text = $"Build encerrado com código {process.ExitCode}";
            }
        }
        catch (Exception error) when (error is IOException or Win32Exception or UnauthorizedAccessException
            or InvalidOperationException or ArgumentException)
        {
            string message = error is Win32Exception { NativeErrorCode: 2 }
                ? "Instale o PowerShell 7 e confira se pwsh.exe está no PATH."
                : error.Message;
            MessageBox.Show(this, message, "PS5 Builder", MessageBoxButtons.OK, MessageBoxIcon.Error);
        }
        finally
        {
            running = false;
            start.Enabled = true;
            options.Enabled = true;
        }
    }

    // "==> [hora | total] etapa" from the script and Ninja's "[feitos/total ..." lines.
    private static readonly Regex StepLine = new(@"^==> \[[^\]]*\] (.+)$");
    private static readonly Regex ProgressLine = new(@"^\s*(?:RADV\s+)?\[(\d+)/(\d+)[\s\]]");

    private void AppendLog(string text)
    {
        if (text.Length == 0)
            return;
        log.AppendText(text);

        // Only whole lines carry the step or the progress; keep the tail for the next read.
        string[] lines = (pendingLine + text).Split('\n');
        pendingLine = lines[^1];
        foreach (string raw in lines[..^1])
        {
            string line = raw.TrimEnd('\r');
            if (StepLine.Match(line) is { Success: true } step)
            {
                currentStep = step.Groups[1].Value;
                progress.Visible = false;
                status.Text = currentStep;
            }
            else if (ProgressLine.Match(line) is { Success: true } count
                && int.TryParse(count.Groups[1].Value, out int done)
                && int.TryParse(count.Groups[2].Value, out int total) && total > 0)
            {
                progress.Maximum = total;
                progress.Value = Math.Min(done, total);
                progress.Visible = true;
                status.Text = $"{currentStep}: {done}/{total} ({done * 100 / total}%)";
            }
        }
    }

    private static string? LastValue(IEnumerable<string> lines, string prefix) =>
        lines.LastOrDefault(line => line.StartsWith(prefix, StringComparison.Ordinal))?[prefix.Length..].Trim();

    private void OpenPath(string? path)
    {
        if (string.IsNullOrEmpty(path))
            return;
        try
        {
            using var process = Process.Start(new ProcessStartInfo(path) { UseShellExecute = true });
        }
        catch (Win32Exception error)
        {
            MessageBox.Show(this, error.Message, "PS5 Builder", MessageBoxButtons.OK, MessageBoxIcon.Error);
        }
    }

    protected override void OnFormClosing(FormClosingEventArgs e)
    {
        if (running && e.CloseReason == CloseReason.UserClosing)
        {
            status.Text = "Aguarde o build ou interrompa pelo terminal com Ctrl+C.";
            e.Cancel = true;
        }
        base.OnFormClosing(e);
    }
}
