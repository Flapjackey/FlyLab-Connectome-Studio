#!/usr/bin/env python3
"""Decode BANC v888 Feather files into a deterministic FlyLab staging bundle.

This adapter owns only source-format decoding and explicit graph selection.
The C++ flylab-import-banc executable owns canonical metadata, validation and
atomic publication of the finished bundle.
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import json
import math
from collections import Counter
from pathlib import Path

import pyarrow as pa
import pyarrow.compute as pc
import pyarrow.csv as arrow_csv
import pyarrow.feather as feather


META_NAME = "banc_888_meta.feather"
EDGES_NAME = "banc_888_edgelist_simple_v2.feather"
NT_NAME = "banc_888_neurotransmitter_prediction_v2.csv"


def source_description(path: Path) -> dict[str, object]:
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(chunk)
    return {"name": path.name, "size_bytes": path.stat().st_size, "sha256": digest.hexdigest()}


def require_columns(table: pa.Table, required: set[str], name: str) -> None:
    missing = sorted(required.difference(table.column_names))
    if missing:
        raise ValueError(f"{name} is missing columns: {', '.join(missing)}")


def parse_position(value: str | None) -> tuple[float, float, float] | None:
    if not value:
        return None
    parts = [part.strip() for part in value.split(",")]
    if len(parts) != 3:
        return None
    try:
        result = tuple(float(part) for part in parts)
    except ValueError:
        return None
    if not all(math.isfinite(item) for item in result):
        return None
    return result  # type: ignore[return-value]


def read_seeds(path: Path) -> list[str]:
    seeds: list[str] = []
    seen: set[str] = set()
    for raw in path.read_text(encoding="utf-8-sig").splitlines():
        value = raw.strip()
        if not value or value.startswith("#"):
            continue
        if value in seen:
            raise ValueError(f"duplicate BANC seed ID: {value}")
        seen.add(value)
        seeds.append(value)
    if not seeds:
        raise ValueError("BANC seed list is empty")
    return seeds


def build_metadata_index(meta: pa.Table) -> dict[str, dict[str, object]]:
    result: dict[str, dict[str, object]] = {}
    for row in meta.to_pylist():
        neuron_id = row["banc_888_id"]
        if not neuron_id or neuron_id in result:
            raise ValueError("BANC metadata contains an empty or duplicate banc_888_id")
        proofread = row["proofread"] == "TRUE" or row["roughly_proofread"] == "TRUE"
        position = parse_position(row["root_position_nm"])
        if proofread and position is not None:
            row["parsed_position"] = position
            result[neuron_id] = row
    return result


def selected_neurotransmitters(nt_path: Path, selected: set[str]) -> dict[str, str]:
    table = arrow_csv.read_csv(nt_path)
    require_columns(table, {"root_id", "neurotransmitter_predicted"}, NT_NAME)
    ids = pc.cast(table["root_id"], pa.string())
    mask = pc.is_in(ids, value_set=pa.array(sorted(selected)))
    filtered = pa.table(
        {"root_id": pc.filter(ids, mask), "nt": pc.filter(table["neurotransmitter_predicted"], mask)}
    )
    return {str(row["root_id"]): (row["nt"] or "unknown") for row in filtered.to_pylist()}


def choose_neurons(
    edges: pa.Table,
    eligible: set[str],
    seeds: list[str],
    hops: int,
    maximum: int,
    minimum_synapses: int,
) -> list[str]:
    missing = [seed for seed in seeds if seed not in eligible]
    if missing:
        raise ValueError("seed IDs are absent, unproofread or lack root_position_nm: " + ", ".join(missing))
    ordered = list(seeds)
    selected = set(seeds)
    threshold = pc.greater_equal(edges["count"], pa.scalar(minimum_synapses, pa.int32()))
    for _ in range(hops):
        if len(selected) >= maximum:
            break
        selected_values = pa.array(sorted(selected))
        incident = pc.or_(
            pc.is_in(edges["pre"], value_set=selected_values),
            pc.is_in(edges["post"], value_set=selected_values),
        )
        rows = edges.filter(pc.and_(threshold, incident)).select(["pre", "post", "count"])
        candidate_strength: dict[str, int] = {}
        for row in rows.to_pylist():
            for candidate in (row["pre"], row["post"]):
                if candidate in selected or candidate not in eligible:
                    continue
                candidate_strength[candidate] = max(candidate_strength.get(candidate, 0), row["count"])
        remaining = maximum - len(selected)
        chosen = sorted(candidate_strength, key=lambda item: (-candidate_strength[item], item))[:remaining]
        if not chosen:
            break
        ordered.extend(chosen)
        selected.update(chosen)
    return ordered


def write_staging(
    raw_root: Path,
    seed_path: Path,
    output: Path,
    hops: int,
    max_neurons: int,
    max_edges: int,
    minimum_synapses: int,
) -> None:
    if not output.is_dir() or any(output.iterdir()):
        raise ValueError("staging directory must exist and be empty")
    paths = {name: raw_root / name for name in (META_NAME, EDGES_NAME, NT_NAME)}
    for path in paths.values():
        if not path.is_file() or path.stat().st_size == 0:
            raise ValueError(f"missing BANC source file: {path}")

    meta = feather.read_table(
        paths[META_NAME],
        columns=[
            "banc_888_id",
            "proofread",
            "roughly_proofread",
            "root_position_nm",
            "cell_type",
            "cell_class",
            "flow",
            "super_class",
            "side",
            "region",
            "neurotransmitter_predicted",
        ],
        memory_map=True,
    )
    require_columns(
        meta,
        {
            "banc_888_id",
            "proofread",
            "roughly_proofread",
            "root_position_nm",
            "cell_type",
            "flow",
        },
        META_NAME,
    )
    metadata = build_metadata_index(meta)
    edges = feather.read_table(
        paths[EDGES_NAME], columns=["pre", "post", "count", "norm"], memory_map=True
    )
    require_columns(edges, {"pre", "post", "count", "norm"}, EDGES_NAME)
    seeds = read_seeds(seed_path)
    ordered_ids = choose_neurons(
        edges, set(metadata), seeds, hops, max_neurons, minimum_synapses
    )
    selected = set(ordered_ids)
    selected_values = pa.array(sorted(selected))
    mask = pc.and_(
        pc.greater_equal(edges["count"], pa.scalar(minimum_synapses, pa.int32())),
        pc.and_(
            pc.not_equal(edges["pre"], edges["post"]),
            pc.and_(
                pc.is_in(edges["pre"], value_set=selected_values),
                pc.is_in(edges["post"], value_set=selected_values),
            ),
        ),
    )
    induced = edges.filter(mask).select(["pre", "post", "count", "norm"])
    if induced.num_rows == 0:
        raise ValueError("selected BANC subgraph contains no edges")
    if induced.num_rows > max_edges:
        raise ValueError(
            f"selected subgraph has {induced.num_rows} edges, exceeding --max-edges {max_edges}"
        )
    local_index = {neuron_id: index for index, neuron_id in enumerate(ordered_ids)}
    edge_rows: list[tuple[int, int, float]] = []
    for row in induced.to_pylist():
        weight = float(row["norm"])
        if not math.isfinite(weight) or weight <= 0.0:
            raise ValueError("BANC normalized edge weight must be finite and positive")
        edge_rows.append((local_index[row["pre"]], local_index[row["post"]], weight))
    edge_rows.sort()

    with (output / "neurons.csv").open("w", encoding="utf-8", newline="") as handle:
        writer = csv.writer(handle, lineterminator="\n")
        writer.writerow(["local_index", "source_neuron_id", "cell_type", "role"])
        for index, neuron_id in enumerate(ordered_ids):
            row = metadata[neuron_id]
            cell_type = row["cell_type"] or row["cell_class"] or row["super_class"] or "unknown"
            role = row["super_class"] or row["flow"] or "unknown"
            writer.writerow([index, neuron_id, cell_type, role])
    with (output / "layout.csv").open("w", encoding="utf-8", newline="") as handle:
        writer = csv.writer(handle, lineterminator="\n")
        writer.writerow(["local_index", "x", "y", "z"])
        for index, neuron_id in enumerate(ordered_ids):
            writer.writerow([index, *metadata[neuron_id]["parsed_position"]])
    with (output / "edges.csv").open("w", encoding="utf-8", newline="") as handle:
        writer = csv.writer(handle, lineterminator="\n")
        writer.writerow(["# source", "target", "weight"])
        writer.writerows(edge_rows)

    nt_by_id = selected_neurotransmitters(paths[NT_NAME], selected)
    neurotransmitter_counts: Counter[str] = Counter()
    for neuron_id in ordered_ids:
        value = metadata[neuron_id]["neurotransmitter_predicted"] or nt_by_id.get(neuron_id, "unknown")
        neurotransmitter_counts[str(value)] += 1
    summary = {
        "schema_version": 1,
        "dataset_id": "banc",
        "dataset_version": "v888",
        "neuron_count": len(ordered_ids),
        "edge_count": len(edge_rows),
        "source_files": {
            "metadata": source_description(paths[META_NAME]),
            "edgelist": source_description(paths[EDGES_NAME]),
            "neurotransmitters": source_description(paths[NT_NAME]),
        },
        "selection": {
            "seed_ids": seeds,
            "hops": hops,
            "max_neurons": max_neurons,
            "max_edges": max_edges,
            "minimum_synapses": minimum_synapses,
            "exclude_self_connections": True,
            "eligible": "proofread_or_roughly_proofread_with_root_position_nm",
            "candidate_order": "maximum_incident_synapse_count_then_banc_888_id",
        },
        "weights": {
            "kind": "post_input_fraction",
            "source_column": "norm",
            "signed": False,
            "raw_count_used_for_threshold_only": True,
        },
        "coordinates": {"source_columns": ["root_position_nm"], "fallback_count": 0},
        "neurotransmitter_counts": dict(sorted(neurotransmitter_counts.items())),
    }
    (output / "export_summary.json").write_text(
        json.dumps(summary, indent=2, sort_keys=True) + "\n", encoding="utf-8"
    )


def positive_int(value: str) -> int:
    parsed = int(value)
    if parsed <= 0:
        raise argparse.ArgumentTypeError("value must be positive")
    return parsed


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("raw_directory", type=Path)
    parser.add_argument("seed_ids", type=Path)
    parser.add_argument("staging_directory", type=Path)
    parser.add_argument("--hops", type=positive_int, default=1)
    parser.add_argument("--max-neurons", type=positive_int, default=5000)
    parser.add_argument("--max-edges", type=positive_int, default=250000)
    parser.add_argument("--minimum-synapses", type=positive_int, default=5)
    args = parser.parse_args()
    write_staging(
        args.raw_directory,
        args.seed_ids,
        args.staging_directory,
        args.hops,
        args.max_neurons,
        args.max_edges,
        args.minimum_synapses,
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
