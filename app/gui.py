"""Desktop interface for the virtual memory simulator."""

import queue
import threading
import tkinter as tk
from tkinter import messagebox, ttk

from simulator import parse_references, run_simulation


class SimulatorGUI:
    def __init__(self, root):
        self.root = root
        root.title("Virtual Memory Simulator")
        root.geometry("760x480")
        root.minsize(560, 350)

        self.references = tk.StringVar(value="1 2 3 1 4 2")
        self.frames = tk.StringVar(value="3")
        self.algorithm = tk.StringVar(value="FIFO")
        self.summary = tk.StringVar(value="Run a simulation to see results.")
        self._result_queue = queue.Queue()
        self._busy = False
        self._pending_steps = []
        self._step_index = 0

        panel = ttk.Frame(root, padding=16)
        panel.pack(fill="both", expand=True)
        panel.columnconfigure(1, weight=1)
        panel.rowconfigure(6, weight=1)

        ttk.Label(panel, text="Virtual Memory Simulator",
                  font=("Arial", 18, "bold")).grid(
            row=0, column=0, columnspan=2, sticky="w", pady=(0, 12))

        ttk.Label(panel, text="Page references").grid(
            row=1, column=0, sticky="w")
        ttk.Entry(panel, textvariable=self.references).grid(
            row=1, column=1, sticky="ew", pady=4)

        ttk.Label(panel, text="Frame count").grid(
            row=2, column=0, sticky="w")
        ttk.Entry(panel, textvariable=self.frames).grid(
            row=2, column=1, sticky="ew", pady=4)

        ttk.Label(panel, text="Algorithm").grid(
            row=3, column=0, sticky="w")
        ttk.Combobox(panel, textvariable=self.algorithm, state="readonly",
                     values=("FIFO", "LRU", "OPTIMAL", "Clock")).grid(
            row=3, column=1, sticky="ew", pady=4)

        self.run_button = ttk.Button(
            panel, text="Run simulation", command=self.run)
        self.run_button.grid(
            row=4, column=0, columnspan=2, sticky="ew", pady=10)

        ttk.Label(panel, textvariable=self.summary).grid(
            row=5, column=0, columnspan=2, sticky="w", pady=(0, 8))

        table = ttk.Frame(panel)
        table.grid(row=6, column=0, columnspan=2, sticky="nsew")
        table.columnconfigure(0, weight=1)
        table.rowconfigure(0, weight=1)

        columns = ("step", "page", "frames", "result", "evicted")
        self.tree = ttk.Treeview(table, columns=columns, show="headings")

        for column, title, width in zip(
            columns, ("Step", "Page", "Frames", "Result", "Evicted"),
            (55, 55, 220, 90, 75)
        ):
            self.tree.heading(column, text=title)
            self.tree.column(column, width=width, minwidth=45)

        self.tree.grid(row=0, column=0, sticky="nsew")

        scroll = ttk.Scrollbar(table, orient="vertical", command=self.tree.yview)
        scroll.grid(row=0, column=1, sticky="ns")
        self.tree.configure(yscrollcommand=scroll.set)

    def run(self):
        if self._busy:
            return

        try:
            references = parse_references(self.references.get())
            frame_count = int(self.frames.get())
        except ValueError as error:
            messagebox.showerror("Input error", str(error), parent=self.root)
            return

        self._busy = True
        self.run_button.configure(state="disabled")
        self.summary.set("Running simulation...")

        worker = threading.Thread(
            target=self._run_in_background,
            args=(self.algorithm.get(), references, frame_count),
            daemon=True,
        )
        worker.start()
        self.root.after(50, self._check_simulation_result)

    def _run_in_background(self, algorithm, references, frame_count):
        try:
            result = run_simulation(algorithm, references, frame_count)
        except Exception as error:
            self._result_queue.put((None, error))
        else:
            self._result_queue.put((result, None))

    def _check_simulation_result(self):
        try:
            result, error = self._result_queue.get_nowait()
        except queue.Empty:
            self.root.after(50, self._check_simulation_result)
            return

        if error is not None:
            self._finish_run()
            messagebox.showerror("Simulation error", str(error), parent=self.root)
            return

        self._pending_steps = result["steps"]
        self._step_index = 0
        self._clear_result_rows()
        self.summary.set(
            f'Page faults: {result["faults"]}   |   Hits: {result["hits"]}'
        )

    def _clear_result_rows(self):
        existing = self.tree.get_children()
        for item in existing[:200]:
            self.tree.delete(item)

        if len(existing) > 200:
            self.root.after(1, self._clear_result_rows)
            return

        self.root.after_idle(self._insert_result_rows)

    def _insert_result_rows(self):
        end = min(self._step_index + 200, len(self._pending_steps))
        for index in range(self._step_index, end):
            step = self._pending_steps[index]
            self.tree.insert("", "end", values=(
                index + 1,
                step["page"],
                " ".join(map(str, step["frames"])),
                "Fault" if step["fault"] else "Hit",
                "-" if step["evicted"] is None else step["evicted"],
            ))
        self._step_index = end

        if self._step_index < len(self._pending_steps):
            self.root.after(1, self._insert_result_rows)
            return

        self._finish_run()

    def _finish_run(self):
        self._busy = False
        self.run_button.configure(state="normal")

def main():
    root = tk.Tk()
    SimulatorGUI(root)
    root.mainloop()


if __name__ == "__main__":
    main()
