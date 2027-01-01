"""Edit and export local Brain Tumbler mod projects using Tk."""
import os
import stat
from pathlib import Path
import tempfile

import mod_pack


class Project:
    """The two editable project files, with checks against external changes."""

    def __init__(self, folder):
        self.folder = Path(folder).absolute()
        if mod_pack.is_link_or_reparse(self.folder) or not self.folder.is_dir():
            raise mod_pack.PackError("Choose a project directory, not a link")
        self.original = {}
        self.disk = {}
        for name in ("manifest.json", "main.lua"):
            raw = self.read(name)
            self.disk[name] = raw
            self.original[name] = raw.replace("\r\n", "\n").replace("\r", "\n")

    def read(self, name):
        if mod_pack.is_link_or_reparse(self.folder):
            raise mod_pack.PackError("Project directory became a link")
        path = self.folder / name
        if mod_pack.is_link_or_reparse(path) or not path.is_file():
            raise mod_pack.PackError(f"{name} must be a regular file")
        limit = mod_pack.MAX_MANIFEST if name == "manifest.json" else mod_pack.MAX_RUNTIME_MOD
        with path.open("rb") as stream:
            data = stream.read(limit + 1)
        if len(data) > limit:
            raise mod_pack.PackError(f"{name} exceeds the runtime size limit")
        return data.decode("utf-8")

    def save(self, manifest, source):
        values = {name: value.replace("\r\n", "\n").replace("\r", "\n")
                  for name, value in (("manifest.json", manifest), ("main.lua", source))}
        self.check_current()
        changes = {}
        for name, value in values.items():
            raw = self.disk[name]
            newline = "\r\n" if "\r\n" in raw else "\r" if "\r" in raw else "\n"
            encoded_text = value.replace("\n", newline)
            limit = mod_pack.MAX_MANIFEST if name == "manifest.json" else mod_pack.MAX_RUNTIME_MOD
            if len(encoded_text.encode("utf-8")) > limit:
                raise mod_pack.PackError(f"{name} exceeds the runtime size limit")
            if value != self.original[name]:
                changes[name] = encoded_text
        staged, backups, published, retained = {}, {}, [], set()

        def prepare(name, raw):
            with tempfile.NamedTemporaryFile(dir=self.folder, delete=False) as stream:
                path = Path(stream.name)
                try:
                    stream.write(raw.encode("utf-8"))
                except BaseException:
                    stream.close()
                    path.unlink(missing_ok=True)
                    raise
            try:
                os.chmod(path, stat.S_IMODE((self.folder / name).stat().st_mode))
            except BaseException:
                path.unlink(missing_ok=True)
                raise
            return path

        try:
            for name, raw in changes.items():
                staged[name] = prepare(name, raw)
                backups[name] = prepare(name, self.disk[name])
            self.check_current()
            try:
                for name, path in staged.items():
                    os.replace(path, self.folder / name)
                    published.append(name)
            except BaseException as error:
                failed = []
                for name in reversed(published):
                    try:
                        os.replace(backups[name], self.folder / name)
                    except OSError:
                        retained.add(backups[name])
                        failed.append(str(backups[name]))
                if failed:
                    raise mod_pack.PackError("Save failed and rollback needs recovery from: " + ", ".join(failed)) from error
                raise
            for name, raw in changes.items():
                self.disk[name] = raw
                self.original[name] = values[name]
        finally:
            for path in (*staged.values(), *backups.values()):
                if path not in retained:
                    path.unlink(missing_ok=True)

    def check_current(self):
        for name, raw in self.disk.items():
            if self.read(name) != raw:
                raise mod_pack.PackError(f"{name} changed outside the editor. Reopen the project first.")

    def validated_pack(self):
        self.check_current()
        data, _ = mod_pack.build_project(self.folder)
        return data, mod_pack.check_runtime_pack(data)

    def export(self, destination):
        destination = Path(destination).absolute()
        if self.folder.resolve() in destination.resolve().parents:
            raise mod_pack.PackError("Export outside the project directory")
        data, manifest = self.validated_pack()
        with destination.open("xb") as stream:
            stream.write(data)
        return manifest


def main():
    import tkinter as tk
    from tkinter import filedialog, messagebox, simpledialog, ttk

    window = tk.Tk()
    window.title("Brain Tumbler Mod Studio")
    window.geometry("900x650")
    project = None
    status = tk.StringVar(value="Open or create a project to begin.")
    toolbar = ttk.Frame(window, padding=8)
    toolbar.pack(fill="x")
    notebook = ttk.Notebook(window)
    notebook.pack(fill="both", expand=True, padx=8)
    editors = []
    for title in ("Manifest", "Lua script"):
        frame = ttk.Frame(notebook)
        notebook.add(frame, text=title)
        editor = tk.Text(frame, undo=True, wrap="none", font="TkFixedFont")
        scroll = ttk.Scrollbar(frame, command=editor.yview)
        editor.configure(yscrollcommand=scroll.set)
        scroll.pack(side="right", fill="y")
        editor.pack(fill="both", expand=True)
        editors.append(editor)
    ttk.Label(window, textvariable=status, padding=8).pack(fill="x")

    def values():
        return tuple(editor.get("1.0", "end-1c") for editor in editors)

    def dirty():
        return project is not None and values() != tuple(project.original.values())

    def report(action):
        try:
            action()
        except (OSError, ValueError, UnicodeError) as exc:
            messagebox.showerror("Mod Studio", str(exc), parent=window)

    def save():
        if project is None:
            return False
        project.save(*values())
        status.set(f"Saved {project.folder}")
        return True

    def leave():
        if not dirty():
            return True
        answer = messagebox.askyesnocancel("Mod Studio", "Save changes before continuing?", parent=window)
        if answer is None:
            return False
        if answer:
            return save()
        return True

    def load(folder):
        nonlocal project
        opened = Project(folder)
        project = opened
        for editor, content in zip(editors, project.original.values()):
            editor.delete("1.0", "end")
            editor.insert("1.0", content)
            editor.edit_reset()
        status.set(str(project.folder))

    def open_project():
        folder = filedialog.askdirectory(parent=window, title="Open mod project")
        if folder and leave():
            load(folder)

    def new_project():
        if not leave():
            return
        kind = simpledialog.askstring("New project", "Template: lua or mode", initialvalue="lua", parent=window)
        if kind is None:
            return
        mod_id = simpledialog.askstring("New project", "Project ID", parent=window)
        if mod_id is None:
            return
        folder = filedialog.askdirectory(parent=window, title="Choose parent directory")
        if folder:
            # Validate the ID before using it as a path component.
            import re
            if not re.fullmatch(r"[a-z0-9][a-z0-9_-]{0,23}", mod_id):
                raise mod_pack.PackError("Use 1-24 lowercase letters, digits, underscores or hyphens")
            destination = Path(folder) / mod_id
            mod_pack.init_project(kind, mod_id, destination)
            load(destination)

    def saved_project():
        if project is None:
            raise mod_pack.PackError("Open or create a project first")
        if dirty() and not save():
            return False
        return True

    def validate():
        if saved_project():
            _, manifest = project.validated_pack()
            status.set(f"Validated {manifest['name']} {manifest['version']}")

    def export():
        if not saved_project():
            return
        _, manifest = project.validated_pack()
        destination = filedialog.asksaveasfilename(parent=window, title="Export mod pack",
                                                    initialfile=manifest["id"] + ".zip",
                                                    defaultextension=".zip", confirmoverwrite=False)
        if destination:
            project.export(destination)
            status.set(f"Exported {destination}")

    def stage():
        if not saved_project():
            return
        project.check_current()
        folder = filedialog.askdirectory(parent=window, title="Choose a separate test mods directory")
        if folder:
            manifest = mod_pack.stage_project(project.folder, folder)
            status.set(f"Staged {manifest['name']} in {folder}")

    def close():
        def finish():
            if leave():
                window.destroy()
        report(finish)

    for title, action in (("New", new_project), ("Open", open_project), ("Save", save),
                          ("Validate", validate), ("Export", export), ("Stage", stage)):
        ttk.Button(toolbar, text=title, command=lambda fn=action: report(fn)).pack(side="left", padx=3)
    window.protocol("WM_DELETE_WINDOW", close)
    window.mainloop()


if __name__ == "__main__":
    main()
