"""
SWAT 3 MENU.DAT Visual Editor
A Tkinter-based tool to visually edit SWAT 3 MENU.DAT layout files.

Usage:
    python menu_editor.py [path/to/MENU.DAT]

Features:
- Parse MENU.DAT into editable structure
- Visual canvas (800x600 base, scalable preview)
- Drag buttons to reposition
- Property panel for editing button fields
- Export back to MENU.DAT format
- Screen selector dropdown
"""

import re
import sys
import os
import zipfile
import tempfile
from PIL import Image, ImageTk
from tkinter import (
    Tk, Canvas, Frame, Label, Entry, Button, OptionMenu, StringVar,
    Text, Scrollbar, messagebox, filedialog, ttk
)
from tkinter.constants import *

# ---------------------------------------------------------------------------
# MENU.DAT Parser
# ---------------------------------------------------------------------------

class ButtonRecord:
    def __init__(self, name, sprite, frames, x, y, sound, flyby, down_effect, extra=""):
        self.name = name
        self.sprite = sprite
        self.frames = frames
        self.x = int(x)
        self.y = int(y)
        self.sound = sound
        self.flyby = flyby
        self.down_effect = down_effect
        self.extra = extra

    def to_line(self):
        parts = [self.name, self.sprite, str(self.frames), str(self.x), str(self.y),
                 self.sound, self.flyby, self.down_effect]
        if self.extra:
            parts.append(self.extra)
        return "\t\t\t\t" + "\t".join(parts)

    def __repr__(self):
        return f"Button({self.name}, {self.sprite}, {self.x}, {self.y})"


class ScreenSection:
    def __init__(self, name):
        self.name = name
        self.subscreens = {}   # name -> SubScreen
        self.order = []

    def add_subscreen(self, ss):
        self.subscreens[ss.name] = ss
        if ss.name not in self.order:
            self.order.append(ss.name)


class SubScreen:
    def __init__(self, name):
        self.name = name
        self.background = ""
        self.buttons = []          # list of ButtonRecord
        self.sprites = []          # list of raw lines
        self.other_sections = {}   # section_name -> list of raw lines
        self.raw_lines = []

    def button_by_name(self, name):
        for b in self.buttons:
            if b.name == name:
                return b
        return None


class MenuDat:
    def __init__(self):
        self.screens = {}          # name -> ScreenSection
        self.screen_order = []
        self.header_lines = []     # lines before first screen
        self.footer_lines = []     # lines after last screen

    def screen_names(self):
        return self.screen_order

    def get_screen(self, name):
        return self.screens.get(name)


def parse_menu_dat(path):
    """Parse a MENU.DAT file into a MenuDat structure."""
    with open(path, "r", encoding="ascii", errors="replace") as f:
        lines = f.read().splitlines()

    menu = MenuDat()

    # We'll do a simple state-machine parser
    # States: 0=top, 1=in MenuInfo, 2=in Screen, 3=in SubScreen, 4=in section
    # We track brace depth and current context

    # First, find MenuInfo block
    i = 0
    # Skip to MenuInfo
    while i < len(lines) and lines[i].strip() != "MenuInfo":
        i += 1
    if i >= len(lines):
        raise ValueError("No MenuInfo found")

    i += 1  # skip "MenuInfo"
    # skip opening brace
    while i < len(lines) and lines[i].strip() != "{":
        i += 1
    i += 1

    # Now parse screens at depth 1 (inside MenuInfo)
    # A screen is a line with single-tab indent (not comment, not brace)
    current_screen = None
    current_subscreen = None
    current_section = None  # "Background", "Buttons", "Sprites", etc.
    brace_depth = 0  # relative to inside MenuInfo

    # We'll track the full content for reconstruction
    # Simpler approach: parse screen by screen

    # Collect all top-level screen blocks
    # Find screen starts
    screen_starts = []
    for idx, line in enumerate(lines):
        if line.startswith("\t") and not line.startswith("\t\t"):
            s = line.strip()
            if s and not s.startswith("//") and not s.startswith("{") and not s.startswith("}"):
                screen_starts.append((idx, s))

    # For each screen, find its matching closing brace
    for si, (start_idx, screen_name) in enumerate(screen_starts):
        if si + 1 < len(screen_starts):
            end_idx = screen_starts[si + 1][0]
        else:
            # find closing brace of MenuInfo
            end_idx = len(lines)
            for j in range(start_idx, len(lines)):
                if lines[j].strip() == "}":
                    # check if this closes MenuInfo (depth 0)
                    # just take first } at column 0 after all screens
                    if lines[j] == "}":
                        end_idx = j
                        break

        screen = ScreenSection(screen_name)

        # Parse subscreens within this screen block
        # Subscreens are at double-tab indent
        sub_starts = []
        for idx in range(start_idx + 1, end_idx):
            line = lines[idx]
            if line.startswith("\t\t") and not line.startswith("\t\t\t"):
                s = line.strip()
                if s and not s.startswith("//") and not s.startswith("{") and not s.startswith("}"):
                    # Only single-token lines are real subscreen names
                    if " " not in s:
                        sub_starts.append((idx, s))

        for si2, (ss_start, ss_name) in enumerate(sub_starts):
            if si2 + 1 < len(sub_starts):
                ss_end = sub_starts[si2 + 1][0]
            else:
                ss_end = end_idx

            subscreen = SubScreen(ss_name)

            # Parse sections within subscreen
            # Sections are at triple-tab indent
            sec_starts = []
            for idx in range(ss_start + 1, ss_end):
                line = lines[idx]
                if line.startswith("\t\t\t") and not line.startswith("\t\t\t\t"):
                    s = line.strip()
                    if s and not s.startswith("//") and not s.startswith("{") and not s.startswith("}"):
                        # Only single-token lines are real section names
                        if " " not in s:
                            sec_starts.append((idx, s))

            for si3, (sec_start, sec_name) in enumerate(sec_starts):
                if si3 + 1 < len(sec_starts):
                    sec_end = sec_starts[si3 + 1][0]
                else:
                    sec_end = ss_end

                # Collect content lines (skip braces and comments)
                content_lines = []
                for idx in range(sec_start + 1, sec_end):
                    line = lines[idx]
                    s = line.strip()
                    if s and not s.startswith("//") and not s.startswith("{") and not s.startswith("}"):
                        content_lines.append(line)

                if sec_name == "Background":
                    if content_lines:
                        subscreen.background = content_lines[0].strip()
                elif sec_name == "Buttons":
                    for cl in content_lines:
                        parts = cl.strip().split()
                        if len(parts) >= 8:
                            btn = ButtonRecord(
                                parts[0], parts[1], parts[2], parts[3], parts[4],
                                parts[5], parts[6], parts[7],
                                parts[8] if len(parts) > 8 else ""
                            )
                            subscreen.buttons.append(btn)
                else:
                    subscreen.other_sections[sec_name] = content_lines

            screen.add_subscreen(subscreen)

        menu.screens[screen_name] = screen
        menu.screen_order.append(screen_name)

    return menu, lines


def write_menu_dat(menu, original_lines, output_path):
    """Write a MenuDat back to MENU.DAT format, preserving structure."""
    # Read from original file (stored path), patch button coordinates
    original_path = getattr(menu, "_original_path", None)
    if original_path is None:
        original_path = "MENU.DAT"
    with open(original_path, "r", encoding="ascii", errors="replace") as f:
        lines = f.read().splitlines()

    # Build a map of (screen, subscreen, button_name) -> ButtonRecord
    btn_map = {}
    for screen_name in menu.screen_order:
        screen = menu.screens[screen_name]
        for ss_name in screen.order:
            ss = screen.subscreens[ss_name]
            for btn in ss.buttons:
                btn_map[(screen_name, ss_name, btn.name)] = btn

    # Now walk original lines and patch button lines
    # Track current screen/subscreen context
    cur_screen = None
    cur_subscreen = None
    result_lines = []
    for line in lines:
        s = line.strip()
        # Detect screen
        if line.startswith("\t") and not line.startswith("\t\t"):
            if s and not s.startswith("//") and not s.startswith("{") and not s.startswith("}"):
                cur_screen = s
                cur_subscreen = None
        elif line.startswith("\t\t") and not line.startswith("\t\t\t"):
            if s and not s.startswith("//") and not s.startswith("{") and not s.startswith("}"):
                cur_subscreen = s

        # Check if this is a button line
        patched = False
        if cur_screen and cur_subscreen:
            parts = s.split()
            if len(parts) >= 8 and not s.startswith("//"):
                btn_name = parts[0]
                key = (cur_screen, cur_subscreen, btn_name)
                if key in btn_map:
                    btn = btn_map[key]
                    # Reconstruct the line preserving original indentation
                    indent = line[:len(line) - len(line.lstrip())]
                    new_parts = [btn.name, btn.sprite, str(btn.frames), str(btn.x), str(btn.y),
                                 btn.sound, btn.flyby, btn.down_effect]
                    if btn.extra:
                        new_parts.append(btn.extra)
                    result_lines.append(indent + "\t".join(new_parts))
                    patched = True

        if not patched:
            result_lines.append(line)

    with open(output_path, "w", encoding="ascii", newline="\r\n") as f:
        f.write("\r\n".join(result_lines) + "\r\n")


# ---------------------------------------------------------------------------
# Tkinter Visual Editor
# ---------------------------------------------------------------------------

BASE_W, BASE_H = 800, 600
SCALE = 1.0

class MenuEditor:
    def __init__(self, root, menu_path=None):
        self.root = root
        self.root.title("SWAT 3 MENU.DAT Editor")
        self.root.geometry("1100x750")

        self.menu = None
        self.menu_path = menu_path
        self.current_screen = None
        self.current_subscreen = None
        self.selected_button = None
        self.canvas_items = {}  # button name -> canvas item id
        self.drag_offset = (0, 0)

        self._build_ui()

        if menu_path and os.path.exists(menu_path):
            self.load_file(menu_path)

    def _build_ui(self):
        # Top bar
        top = Frame(self.root)
        top.pack(fill=X, padx=5, pady=5)

        Button(top, text="Open MENU.DAT", command=self.open_file).pack(side=LEFT, padx=2)
        Button(top, text="Save", command=self.save_file).pack(side=LEFT, padx=2)
        Button(top, text="Save As", command=self.save_as).pack(side=LEFT, padx=2)

        Label(top, text="Screen:").pack(side=LEFT, padx=(20, 2))
        self.screen_var = StringVar()
        self.screen_menu = OptionMenu(top, self.screen_var, [])
        self.screen_menu.pack(side=LEFT, padx=2)
        self.screen_var.trace_add("write", lambda *a: self.on_screen_change())

        Label(top, text="SubScreen:").pack(side=LEFT, padx=(10, 2))
        self.sub_var = StringVar()
        self.sub_menu = OptionMenu(top, self.sub_var, [])
        self.sub_menu.pack(side=LEFT, padx=2)
        self.sub_var.trace_add("write", lambda *a: self.on_subscreen_change())

        self.show_all_var = StringVar(value="0")
        cb = ttk.Checkbutton(top, text="Show all subscreens", variable=self.show_all_var,
                             command=self.on_screen_change)
        cb.pack(side=LEFT, padx=(10, 2))

        Label(top, text="Scale:").pack(side=LEFT, padx=(20, 2))
        self.scale_var = StringVar(value="1.0")
        scale_entry = Entry(top, textvariable=self.scale_var, width=5)
        scale_entry.pack(side=LEFT, padx=2)
        Button(top, text="Apply", command=self.apply_scale).pack(side=LEFT, padx=2)

        # Main area: canvas + property panel
        main = Frame(self.root)
        main.pack(fill=BOTH, expand=True, padx=5, pady=5)

        # Canvas
        canvas_frame = Frame(main)
        canvas_frame.pack(side=LEFT, fill=BOTH, expand=True)

        self.canvas = Canvas(canvas_frame, width=int(BASE_W * SCALE), height=int(BASE_H * SCALE),
                            bg="#1a1a2e", highlightthickness=1, highlightbackground="#444")
        self.canvas.pack(fill=BOTH, expand=True)
        self.canvas.bind("<Button-1>", self.on_canvas_click)
        self.canvas.bind("<B1-Motion>", self.on_canvas_drag)
        self.canvas.bind("<ButtonRelease-1>", self.on_canvas_release)

        # Property panel
        prop_frame = Frame(main, width=300)
        prop_frame.pack(side=RIGHT, fill=Y, padx=(5, 0))
        prop_frame.pack_propagate(False)

        Label(prop_frame, text="Button Properties", font=("Arial", 12, "bold")).pack(pady=5)

        self.prop_fields = {}
        field_names = ["name", "sprite", "frames", "x", "y", "sound", "flyby", "down_effect", "extra"]
        for fn in field_names:
            row = Frame(prop_frame)
            row.pack(fill=X, pady=2)
            Label(row, text=fn.capitalize() + ":", width=12, anchor=W).pack(side=LEFT)
            var = StringVar()
            entry = Entry(row, textvariable=var, width=20)
            entry.pack(side=LEFT, fill=X, expand=True)
            self.prop_fields[fn] = var

        Button(prop_frame, text="Apply Changes", command=self.apply_properties).pack(pady=10)

        # Status bar
        self.status = Label(self.root, text="Ready", anchor=W, relief=SUNKEN)
        self.status.pack(fill=X, side=BOTTOM)

    def load_file(self, path):
        try:
            self.menu, original_lines = parse_menu_dat(path)
            self.menu._original_path = path
            self.menu_path = path
            self._update_screen_list()
            self.status.config(text=f"Loaded: {path} ({len(self.menu.screen_order)} screens)")
        except Exception as e:
            messagebox.showerror("Error", f"Failed to parse: {e}")

    def open_file(self):
        path = filedialog.askopenfilename(
            title="Open MENU.DAT or .res archive",
            filetypes=[("MENU.DAT", "MENU.DAT"), ("Res archives", "*.res"), ("DAT files", "*.dat"), ("All files", "*.*")]
        )
        if not path:
            return
        if path.lower().endswith(".res"):
            self.open_from_res(path)
        else:
            self.load_file(path)

    def open_from_res(self, res_path):
        try:
            z = zipfile.ZipFile(res_path)
            # Find MENU.DAT inside
            menu_entries = [n for n in z.namelist() if n.upper().endswith("MENU.DAT")]
            if not menu_entries:
                messagebox.showerror("Error", "No MENU.DAT found in .res archive")
                return
            entry = menu_entries[0]
            data = z.read(entry)
            # Write to temp file
            tmp = os.path.join(tempfile.gettempdir(), "MENU.DAT")
            with open(tmp, "wb") as f:
                f.write(data)
            self._res_path = res_path
            self._res_entry = entry
            self.load_file(tmp)
            self.status.config(text=f"Loaded MENU.DAT from {res_path} ({entry})")
        except Exception as e:
            messagebox.showerror("Error", f"Failed to open .res: {e}")

    def save_file(self):
        if hasattr(self, "_res_path") and self._res_path:
            self.save_to_res()
            return
        if not self.menu_path:
            self.save_as()
            return
        try:
            write_menu_dat(self.menu, None, self.menu_path)
            self.status.config(text=f"Saved: {self.menu_path}")
        except Exception as e:
            messagebox.showerror("Error", f"Failed to save: {e}")

    def save_to_res(self):
        try:
            # Write to temp file first
            tmp = os.path.join(tempfile.gettempdir(), "MENU.DAT")
            write_menu_dat(self.menu, None, tmp)
            # Read the updated data
            with open(tmp, "rb") as f:
                new_data = f.read()
            # Rewrite the .res archive with updated MENU.DAT
            res_path = self._res_path
            entry = self._res_entry
            z = zipfile.ZipFile(res_path, "r")
            items = [(n, z.read(n)) for n in z.namelist()]
            z.close()
            # Update the entry
            items = [(n, new_data if n == entry else d) for n, d in items]
            # Write new zip
            new_res = res_path + ".tmp"
            zout = zipfile.ZipFile(new_res, "w", zipfile.ZIP_DEFLATED)
            for n, d in items:
                zout.writestr(n, d)
            zout.close()
            # Replace original
            os.replace(new_res, res_path)
            self.status.config(text=f"Saved MENU.DAT to {res_path}")
        except Exception as e:
            messagebox.showerror("Error", f"Failed to save to .res: {e}")

    def save_as(self):
        path = filedialog.asksaveasfilename(
            title="Save MENU.DAT",
            defaultextension=".dat",
            filetypes=[("DAT files", "*.dat"), ("All files", "*.*")]
        )
        if path:
            self.menu_path = path
            self.save_file()

    def _update_screen_list(self):
        screens = self.menu.screen_order
        menu = self.screen_menu["menu"]
        menu.delete(0, "end")
        for s in screens:
            menu.add_command(label=s, command=lambda v=s: self.screen_var.set(v))
        if screens:
            self.screen_var.set(screens[0])

    def on_screen_change(self):
        screen_name = self.screen_var.get()
        if not screen_name or not self.menu:
            return
        screen = self.menu.get_screen(screen_name)
        if not screen:
            return
        self.current_screen = screen
        show_all = self.show_all_var.get() == "1"
        if show_all:
            subs = screen.order
        else:
            # Only show subscreens that look like "main" screens
            # (end with Main, or are the screen name itself, or have buttons)
            subs = [s for s in screen.order
                    if s.endswith("Main") or s.endswith("Main_Main")
                    or s == screen.name or screen.subscreens[s].buttons]
            if not subs:
                subs = screen.order
        menu = self.sub_menu["menu"]
        menu.delete(0, "end")
        for s in subs:
            menu.add_command(label=s, command=lambda v=s: self.sub_var.set(v))
        if subs:
            self.sub_var.set(subs[0])

    def on_subscreen_change(self):
        if not self.current_screen:
            return
        ss_name = self.sub_var.get()
        if not ss_name:
            return
        self.current_subscreen = self.current_screen.subscreens.get(ss_name)
        self.refresh_canvas()

    def apply_scale(self):
        try:
            global SCALE
            SCALE = float(self.scale_var.get())
            self.canvas.config(width=int(BASE_W * SCALE), height=int(BASE_H * SCALE))
            self.refresh_canvas()
        except ValueError:
            pass

    def _load_background_image(self, sprite_name):
        """Try to load a background BMP from the .res archive."""
        if not hasattr(self, "_res_path") or not self._res_path:
            return None
        try:
            z = zipfile.ZipFile(self._res_path)
            # Search for the sprite name as a .bmp file
            target = sprite_name.lower() + ".bmp"
            for name in z.namelist():
                if name.lower().endswith(target):
                    data = z.read(name)
                    # Save to temp and load with PIL
                    tmp = os.path.join(tempfile.gettempdir(), "bg.bmp")
                    with open(tmp, "wb") as f:
                        f.write(data)
                    img = Image.open(tmp)
                    # Scale to canvas size
                    w = int(BASE_W * SCALE)
                    h = int(BASE_H * SCALE)
                    img = img.resize((w, h), Image.LANCZOS)
                    return ImageTk.PhotoImage(img)
            z.close()
        except Exception:
            pass
        return None

    def _estimate_button_size(self, btn):
        """Estimate button dimensions based on sprite name."""
        name = btn.sprite.lower()
        # Common patterns
        if "button" in name:
            return 120, 35
        if "dot" in name or "mission_dots" in name:
            return 30, 30
        if "eagle" in name:
            return 60, 60
        if "background" in name:
            return 0, 0  # skip backgrounds
        return 80, 30

    def refresh_canvas(self):
        self.canvas.delete("all")
        self.canvas_items.clear()
        if not self.current_subscreen:
            return

        ss = self.current_subscreen

        # Try to load background image
        bg_img = None
        if ss.background:
            bg_img = self._load_background_image(ss.background)
        if bg_img:
            self._bg_photo = bg_img  # keep reference
            self.canvas.create_image(0, 0, image=bg_img, anchor=NW)
        else:
            # Draw background name as text
            self.canvas.create_text(10, 10, text=f"Background: {ss.background}",
                                  fill="#888", anchor=NW, font=("Consolas", 10))

        # Draw buttons
        for btn in ss.buttons:
            x = int(btn.x * SCALE)
            y = int(btn.y * SCALE)
            bw, bh = self._estimate_button_size(btn)
            bw = int(bw * SCALE)
            bh = int(bh * SCALE)
            if bw == 0 or bh == 0:
                continue
            rect = self.canvas.create_rectangle(
                x, y, x + bw, y + bh,
                fill="#2a4a7f", outline="#5a8acf", width=2,
                tags=("button", btn.name)
            )
            text = self.canvas.create_text(
                x + bw // 2, y + bh // 2,
                text=btn.name, fill="white", font=("Arial", max(8, int(9 * SCALE))),
                tags=("button", btn.name)
            )
            self.canvas_items[btn.name] = (rect, text, btn, bw, bh)

    def on_canvas_click(self, event):
        # Find which button was clicked
        items = self.canvas.find_overlapping(event.x - 2, event.y - 2, event.x + 2, event.y + 2)
        for item in items:
            tags = self.canvas.gettags(item)
            for tag in tags:
                if tag != "button" and tag in self.canvas_items:
                    self.selected_button = tag
                    self.load_properties(tag)
                    # Compute drag offset
                    btn = self.current_subscreen.button_by_name(tag)
                    if btn:
                        self.drag_offset = (event.x - int(btn.x * SCALE),
                                           event.y - int(btn.y * SCALE))
                    return
        self.selected_button = None

    def on_canvas_drag(self, event):
        if not self.selected_button or not self.current_subscreen:
            return
        btn = self.current_subscreen.button_by_name(self.selected_button)
        if not btn:
            return
        new_x = int((event.x - self.drag_offset[0]) / SCALE)
        new_y = int((event.y - self.drag_offset[1]) / SCALE)
        btn.x = new_x
        btn.y = new_y
        # Update property fields
        self.prop_fields["x"].set(str(new_x))
        self.prop_fields["y"].set(str(new_y))
        self.refresh_canvas()

    def on_canvas_release(self, event):
        pass

    def load_properties(self, btn_name):
        btn = self.current_subscreen.button_by_name(btn_name)
        if not btn:
            return
        self.prop_fields["name"].set(btn.name)
        self.prop_fields["sprite"].set(btn.sprite)
        self.prop_fields["frames"].set(str(btn.frames))
        self.prop_fields["x"].set(str(btn.x))
        self.prop_fields["y"].set(str(btn.y))
        self.prop_fields["sound"].set(btn.sound)
        self.prop_fields["flyby"].set(btn.flyby)
        self.prop_fields["down_effect"].set(btn.down_effect)
        self.prop_fields["extra"].set(btn.extra)

    def apply_properties(self):
        if not self.selected_button or not self.current_subscreen:
            return
        btn = self.current_subscreen.button_by_name(self.selected_button)
        if not btn:
            return
        old_name = btn.name
        btn.name = self.prop_fields["name"].get()
        btn.sprite = self.prop_fields["sprite"].get()
        btn.frames = self.prop_fields["frames"].get()
        btn.x = int(self.prop_fields["x"].get())
        btn.y = int(self.prop_fields["y"].get())
        btn.sound = self.prop_fields["sound"].get()
        btn.flyby = self.prop_fields["flyby"].get()
        btn.down_effect = self.prop_fields["down_effect"].get()
        btn.extra = self.prop_fields["extra"].get()

        # Update selected_button if name changed
        if btn.name != old_name:
            self.selected_button = btn.name
            self.canvas_items[btn.name] = self.canvas_items.pop(old_name)

        self.refresh_canvas()
        self.status.config(text=f"Updated button: {btn.name}")


def main():
    root = Tk()
    path = sys.argv[1] if len(sys.argv) > 1 else None
    app = MenuEditor(root, path)
    root.mainloop()


if __name__ == "__main__":
    main()
