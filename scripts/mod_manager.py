"""Manage validated local mod packs in Mod Studio."""
import os
from pathlib import Path
import subprocess
import sys

import mod_pack


def open_pack_manager(parent):
    import tkinter as tk
    from tkinter import filedialog, messagebox, simpledialog, ttk

    window = tk.Toplevel(parent)
    window.title("Brain Tumbler Mod Packs")
    window.geometry("760x490")
    window.minsize(650, 390)
    folder = None
    packs = {}
    folder_text = tk.StringVar(value="Choose the mods folder used by your game.")
    status = tk.StringVar(value="Close the game before changing packs.")

    folder_bar = ttk.Frame(window, padding=8)
    folder_bar.pack(fill="x")
    ttk.Label(window, textvariable=folder_text, padding=(8, 0), wraplength=630).pack(anchor="w")
    toolbar = ttk.Frame(window, padding=(8, 8, 8, 0))
    toolbar.pack(fill="x")

    listing = ttk.Frame(window, padding=8)
    listing.pack(fill="both", expand=True)
    tree = ttk.Treeview(listing, columns=("name", "version", "author", "state"), show="headings", selectmode="browse")
    scrollbar = ttk.Scrollbar(listing, command=tree.yview)
    tree.configure(yscrollcommand=scrollbar.set)
    scrollbar.pack(side="right", fill="y")
    tree.pack(side="left", fill="both", expand=True)
    for column, title, width in (("name", "Name", 230), ("version", "Version", 95),
                                 ("author", "Author", 165), ("state", "State", 85)):
        tree.heading(column, text=title)
        tree.column(column, width=width, stretch=column in ("name", "author"))

    details = tk.Text(window, height=5, wrap="word", state="disabled")
    details.pack(fill="x", padx=8)
    ttk.Label(window, textvariable=status, wraplength=630, padding=8).pack(anchor="w")

    def report(action):
        try:
            action()
        except (OSError, ValueError) as exc:
            messagebox.showerror("Mod Packs", str(exc), parent=window)

    def selected():
        return next(iter(tree.selection()), None)

    def update_selection(_event=None):
        pack_id = selected()
        details.configure(state="normal")
        details.delete("1.0", "end")
        if pack_id in packs:
            manifest, enabled = packs[pack_id]
            fields = [f"ID: {pack_id}", manifest.get("description", ""),
                      f"Requires: {manifest['requires']}" if manifest.get("requires") else "",
                      f"Conflicts: {manifest['incompatible']}" if manifest.get("incompatible") else "",
                      "Requires client content" if manifest.get("clientRequired") else ""]
            details.insert("1.0", "\n".join(field for field in fields if field))
            toggle.configure(text="Disable" if enabled else "Enable")
        else:
            toggle.configure(text="Enable")
        details.configure(state="disabled")
        for action in (toggle, update_button, remove_button):
            action.configure(state="normal" if pack_id in packs else "disabled")
        opener.configure(state="normal" if folder is not None and folder.is_dir() else "disabled")
        for action in (installer, refresher):
            action.configure(state="normal" if folder is not None else "disabled")

    def show_packs(rows, keep=None):
        packs.clear()
        tree.delete(*tree.get_children())
        for manifest, enabled in rows:
            pack_id = manifest["id"]
            packs[pack_id] = manifest, enabled
            tree.insert("", "end", iid=pack_id, values=(manifest["name"], manifest["version"],
                        manifest.get("author", ""), "Enabled" if enabled else "Disabled"))
        if keep in packs:
            tree.selection_set(keep)
            tree.see(keep)
        update_selection()

    def refresh(keep=None):
        show_packs(mod_pack.installed_packs(folder), keep)

    def use_folder(path):
        nonlocal folder
        if not path:
            return
        chosen = Path(path).expanduser().absolute()
        rows = mod_pack.installed_packs(chosen)
        folder = chosen
        folder_text.set(str(folder))
        show_packs(rows)
        if folder.is_dir():
            status.set("Close the game before changing packs.")
        else:
            status.set("Install a ZIP to create this mods folder.")

    def choose_folder():
        use_folder(filedialog.askdirectory(parent=window, title="Choose the game's mods folder", mustexist=True))

    def enter_path():
        chosen = simpledialog.askstring("Mods folder", "Enter the game's mods folder path",
                                        parent=window, initialvalue=str(folder) if folder else "")
        use_folder(chosen)

    def open_folder():
        if os.name == "nt":
            os.startfile(str(folder))
        else:
            command = "open" if sys.platform == "darwin" else "xdg-open"
            subprocess.Popen([command, str(folder)])

    def choose_zip(title):
        return filedialog.askopenfilename(parent=window, title=title,
                                          filetypes=[("Mod pack ZIP", "*.zip")])

    def install_pack():
        source = choose_zip("Install a mod pack")
        if source:
            manifest = mod_pack.install(source, folder)
            refresh(manifest["id"])
            status.set(f"Installed {manifest['name']}.")

    def toggle_pack():
        pack_id = selected()
        manifest, enabled = packs[pack_id]
        mod_pack.set_enabled(folder, pack_id, not enabled)
        refresh(pack_id)
        status.set(f"{'Disabled' if enabled else 'Enabled'} {manifest['name']}.")

    def backup_folder():
        return folder.with_name(folder.name + "-backups")

    def update_pack():
        pack_id = selected()
        source = choose_zip(f"Choose an update ZIP for {pack_id}")
        if source:
            manifest, saved = mod_pack.update_pack(source, folder, backup_folder(), expected_id=pack_id)
            refresh(pack_id)
            status.set(f"Updated {manifest['name']}. Backup at {saved}.")

    def remove_pack():
        pack_id = selected()
        name = packs[pack_id][0]["name"]
        if messagebox.askyesno("Remove mod pack", f"Move {name} to the backup folder?", parent=window):
            saved = mod_pack.remove_pack(folder, pack_id, backup_folder())
            refresh()
            status.set(f"Moved {name} to {saved}.")

    def button(title, action, container=toolbar):
        control = ttk.Button(container, text=title, command=lambda: report(action))
        control.pack(side="left", padx=(0, 4))
        return control

    button("Choose Folder", choose_folder, folder_bar)
    button("Enter Path", enter_path, folder_bar)
    opener = button("Open Folder", open_folder, folder_bar)
    installer = button("Install ZIP", install_pack)
    toggle = button("Enable", toggle_pack)
    update_button = button("Update", update_pack)
    remove_button = button("Remove", remove_pack)
    refresher = button("Refresh", lambda: refresh(selected()))
    tree.bind("<<TreeviewSelect>>", update_selection)
    update_selection()
    return window
