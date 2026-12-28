"""Desktop front end for the same converter as the command line."""
from pathlib import Path
import queue
import subprocess
import sys
import threading

try:
    import tkinter as tk
    from tkinter import filedialog, messagebox, ttk
except ImportError:
    sys.exit("Install Tk for your Python or run ./OpenSK --help for the command line.")

import options95

root = tk.Tk()
root.title("OpenSK · New Nintendo 3DS")
form = ttk.Frame(root, padding=18)
form.pack(fill="both", expand=True)
form.columnconfigure(1, weight=1)
form.rowconfigure(7, weight=1)
fields = {}
events = queue.Queue()
busy = False


def choose(var):
    path = filedialog.askdirectory()
    if path:
        var.set(path)


for row, (title, values) in enumerate([
        ("Skyrim Data", None), ("Output folder", None), ("Profile", list(options95.CAPS)),
        ("Text", ["Auto", *options95.TEXT_LANGUAGES]), ("Voices", ["Off", "Original", *options95.CODES])]):
    var = fields[title] = tk.StringVar()
    ttk.Label(form, text=title).grid(row=row, column=0, sticky="w")
    if values:
        var.set("Balanced" if row == 2 else values[0])
        widget = ttk.Combobox(form, state="readonly", values=values, textvariable=var)
    else:
        widget = ttk.Entry(form, textvariable=var)
        ttk.Button(form, text="Browse…", command=lambda v=var: choose(v)).grid(row=row, column=2)
    widget.grid(row=row, column=1, sticky="ew", padx=10, pady=4)


def run(cmd):
    try:
        with subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              text=True, errors="replace") as child:
            for line in child.stdout:
                events.put(line)
            events.put(child.wait())
    except OSError as error:
        events.put(str(error)+"\n")
        events.put(1)


def start(verify):
    global busy
    data, out, profile, text, voice = [v.get().strip() for v in fields.values()]
    if busy:
        return
    if not out or (not data and not verify):
        messagebox.showwarning("OpenSK", "Choose the required folders.")
        return
    script = "verify95.py" if verify else "portable93.py"
    cmd = [sys.executable, "-u", str(Path(__file__).with_name(script)), "--output", out]
    if not verify:
        cmd += ["--data", data, "--profile", profile, "--text", text, "--voice", voice]
        if pvs.get():
            cmd.append("--pvs")
        if spatial.get():
            cmd.append("--spatial")
        if probes.get():
            cmd.append("--probes")
        if terrain.get() != "Off":
            cmd.extend(["--terrain-batches", terrain.get()])
    busy = True
    status.set("Verifying…" if verify else "Converting…")
    for button in buttons:
        button.state(["disabled"])
    log.delete("1.0", "end")
    threading.Thread(target=run, args=(cmd,)).start()


def refresh():
    global busy
    while not events.empty():
        event = events.get()
        if isinstance(event, int):
            busy = False
            status.set("Failed · see log" if event else "Complete")
            for button in buttons:
                button.state(["!disabled"])
        else:
            log.insert("end", event)
            log.see("end")
    root.after(100, refresh)


status = tk.StringVar(value="Ready")
ttk.Label(form, textvariable=status).grid(row=6, column=0, sticky="w")
pvs = tk.BooleanVar()
spatial = tk.BooleanVar()
options = ttk.Frame(form)
options.grid(row=5, column=0, columnspan=3, sticky="w", pady=6)
probes = tk.BooleanVar()
terrain = tk.StringVar(value="Off")
ttk.Checkbutton(options, text="City visibility (slow)", variable=pvs).grid(row=0,column=0,sticky="w")
ttk.Checkbutton(options, text="Spatial (beta)", variable=spatial).grid(row=0,column=1,sticky="w")
ttk.Checkbutton(options, text="Light probes (beta)", variable=probes).grid(row=0,column=2,sticky="w")
ttk.Label(options, text="Terrain batches (beta)").grid(row=1,column=0,sticky="w")
ttk.Combobox(options, state="readonly", values=("Off","cut","both"), width=9,
             textvariable=terrain).grid(row=1,column=1,sticky="w")
buttons = [ttk.Button(form, text=name, command=lambda i=i: start(i))
           for i, name in enumerate(("Convert", "Verify"))]
for i, button in enumerate(buttons):
    button.grid(row=6, column=i+1, sticky="e", pady=8)
log = tk.Text(form, height=13, width=76, wrap="word")
log.grid(row=7, column=0, columnspan=3, sticky="nsew")
root.protocol("WM_DELETE_WINDOW", lambda: messagebox.showinfo("OpenSK", "Wait for the current task to finish.")
              if busy else root.destroy())
refresh()
root.mainloop()
