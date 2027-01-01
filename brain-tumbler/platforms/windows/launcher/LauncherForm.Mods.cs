using System;
using System.Collections.Generic;
using System.IO;
using System.Windows.Forms;

namespace BrainTumbler
{
    partial class LauncherForm
    {
        const int ModsPageIndex = 9;
        readonly List<ModPack> installedMods = new List<ModPack>();
        FluentCombo modChoice;
        FluentButton modToggle;
        FluentButton modRemove;
        InkLabel modDetails;

        Surface BuildModsPage()
        {
            var page = NewPage();
            int y = AddHeading(page, "Mod Packs", 4);
            y = AddNote(page, y, "Changes apply the next time the game loads mods. Install packs in Mod Studio.");
            var folder = HostingButton("Open Folder", false, OpenModsFolder);
            var refresh = HostingButton("Refresh", false, ReloadMods);
            AddRow(page, y, "Mods Folder", "Open the folder used by the multiplayer mod.", folder, refresh);
            modChoice = new FluentCombo { Width = 250 };
            modChoice.SelectedIndexChanged += (o, e) => ShowModChoice();
            var row = AddRow(page, y + 64, "Installed Pack", "Choose a pack to view its state.", modChoice);
            modDetails = row.Help;
            modToggle = HostingButton("Enable", true, ToggleMod);
            modRemove = HostingButton("Remove", false, RemoveMod);
            AddRow(page, y + 128, "Pack State", "Removal moves the pack to a backup folder.", modToggle, modRemove);
            return page;
        }

        string ModsFolder()
        {
            string game = tbGameDir == null ? null : tbGameDir.Text.Trim();
            return ModPacks.Folder(LauncherCore.IsValidGameDir(game) ? game : null);
        }

        void OpenModsFolder()
        {
            try
            {
                string folder = ModsFolder();
                if (folder == null) throw new IOException("Select a game folder on the Launch page first.");
                Directory.CreateDirectory(folder);
                WindowsFiles.OpenFolder(folder);
            }
            catch (Exception ex) { MessageBox.Show(this, ex.Message, "Mods"); }
        }

        void ReloadMods()
        {
            if (modChoice == null) return;
            try
            {
                installedMods.Clear();
                installedMods.AddRange(ModPacks.Installed(ModsFolder()));
                modChoice.Items.Clear();
                foreach (var pack in installedMods) modChoice.Items.Add(pack.Name);
                if (installedMods.Count > 0) modChoice.SelectedIndex = 0;
                ShowModChoice();
            }
            catch (Exception ex) { MessageBox.Show(this, ex.Message, "Mods"); }
        }

        void ShowModChoice()
        {
            if (modChoice == null || modToggle == null || modDetails == null) return;
            int i = modChoice.SelectedIndex;
            bool valid = i >= 0 && i < installedMods.Count;
            modToggle.Enabled = valid;
            modRemove.Enabled = valid;
            if (!valid)
            {
                modDetails.Text = "No installed packs. Install a pack in Mod Studio, then refresh.";
                return;
            }
            var pack = installedMods[i];
            modDetails.Text = pack.Version + (string.IsNullOrEmpty(pack.Author) ? "" : " · " + pack.Author);
            if (!string.IsNullOrEmpty(pack.Requires)) modDetails.Text += " · Requires: " + pack.Requires;
            if (!string.IsNullOrEmpty(pack.Incompatible)) modDetails.Text += " · Conflicts: " + pack.Incompatible;
            if (pack.ClientRequired) modDetails.Text += " · Client content required";
            modToggle.Text = pack.Enabled ? "Disable" : "Enable";
        }

        void RemoveMod()
        {
            int i = modChoice.SelectedIndex;
            if (i < 0 || i >= installedMods.Count) return;
            var pack = installedMods[i];
            if (MessageBox.Show(this, "Close the game before removing " + pack.Name + ". Move this pack to a backup folder?",
                "Remove Mod Pack", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return;
            try
            {
                string saved = ModPacks.Remove(ModsFolder(), pack.Id);
                MessageBox.Show(this, "Pack moved to " + saved, "Mods");
            }
            catch (Exception ex) { MessageBox.Show(this, ex.Message, "Mods"); }
            ReloadMods();
        }

        void ToggleMod()
        {
            int i = modChoice.SelectedIndex;
            if (i < 0 || i >= installedMods.Count) return;
            var pack = installedMods[i];
            try { ModPacks.SetEnabled(ModsFolder(), pack.Id, !pack.Enabled); }
            catch (Exception ex) { MessageBox.Show(this, ex.Message, "Mods"); }
            ReloadMods();
        }
    }
}
