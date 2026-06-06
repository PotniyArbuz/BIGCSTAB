import os
import pandas as pd
import matplotlib.pyplot as plt


CSV_PATH = "output/bicgstab_benchmark.csv"
OUTPUT_DIR = "output/benchmark_plots"


def ensure_output_dir():
    os.makedirs(OUTPUT_DIR, exist_ok=True)


def plot_time_by_threads(df):
    for matrix_name, group in df.groupby("matrix_name"):
        group = group.sort_values("threads")

        plt.figure(figsize=(9, 5))
        plt.plot(group["threads"], group["time_ms"], marker="o")
        plt.title(f"BiCGSTAB time by thread count\n{matrix_name}")
        plt.xlabel("Threads")
        plt.ylabel("Time, ms")
        plt.grid(True)

        filename = os.path.join(
            OUTPUT_DIR,
            f"time_by_threads_{matrix_name}.png"
        )

        plt.savefig(filename, dpi=160, bbox_inches="tight")
        plt.close()


def plot_speedup_by_threads(df):
    for matrix_name, group in df.groupby("matrix_name"):
        group = group.sort_values("threads")

        plt.figure(figsize=(9, 5))
        plt.plot(group["threads"], group["speedup_vs_one_thread"], marker="o")
        plt.axhline(y=1.0, linestyle="--")
        plt.title(f"BiCGSTAB speedup by thread count\n{matrix_name}")
        plt.xlabel("Threads")
        plt.ylabel("Speedup vs 1 thread")
        plt.grid(True)

        filename = os.path.join(
            OUTPUT_DIR,
            f"speedup_by_threads_{matrix_name}.png"
        )

        plt.savefig(filename, dpi=160, bbox_inches="tight")
        plt.close()


def plot_best_time_by_matrix_size(df):
    best_rows = []

    for matrix_name, group in df.groupby("matrix_name"):
        best = group.loc[group["time_ms"].idxmin()]
        best_rows.append(best)

    best_df = pd.DataFrame(best_rows)
    best_df = best_df.sort_values("size")

    plt.figure(figsize=(10, 5))
    plt.plot(best_df["size"], best_df["time_ms"], marker="o")

    for _, row in best_df.iterrows():
        plt.annotate(
            f"{int(row['threads'])}t",
            (row["size"], row["time_ms"]),
            textcoords="offset points",
            xytext=(0, 8),
            ha="center"
        )

    plt.title("Best BiCGSTAB time by matrix size")
    plt.xlabel("Matrix size / unknowns")
    plt.ylabel("Best time, ms")
    plt.grid(True)

    filename = os.path.join(OUTPUT_DIR, "best_time_by_matrix_size.png")
    plt.savefig(filename, dpi=160, bbox_inches="tight")
    plt.close()


def plot_heatmap_like_table(df):
    pivot = df.pivot_table(
        index="matrix_name",
        columns="threads",
        values="time_ms",
        aggfunc="mean"
    )

    plt.figure(figsize=(10, 6))
    plt.imshow(pivot.values, aspect="auto")

    plt.xticks(range(len(pivot.columns)), pivot.columns)
    plt.yticks(range(len(pivot.index)), pivot.index)

    plt.colorbar(label="Time, ms")
    plt.title("BiCGSTAB time heatmap")
    plt.xlabel("Threads")
    plt.ylabel("Matrix")

    for i in range(len(pivot.index)):
      for j in range(len(pivot.columns)):
        value = pivot.values[i, j]
        plt.text(j, i, f"{value:.0f}", ha="center", va="center")

    filename = os.path.join(OUTPUT_DIR, "time_heatmap.png")
    plt.savefig(filename, dpi=160, bbox_inches="tight")
    plt.close()


def main():
    ensure_output_dir()

    df = pd.read_csv(CSV_PATH)

    print("Loaded:")
    print(df)

    plot_time_by_threads(df)
    plot_speedup_by_threads(df)
    plot_best_time_by_matrix_size(df)
    plot_heatmap_like_table(df)

    print(f"\nPlots saved to: {OUTPUT_DIR}")


if __name__ == "__main__":
    main()