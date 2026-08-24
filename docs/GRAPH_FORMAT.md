# Subgraph edge format

The first executable connectome interchange is a UTF-8 CSV with rows:

```text
source_neuron_index,target_neuron_index,weight
```

Each bundle contains `metadata.json`, `neurons.csv`, and `edges.csv`. Indices are
contiguous within an experiment-local subgraph. The importer maps original
connectome neuron IDs to these indices and must never discard the original IDs.

An optional reviewed spatial layout uses `layout.csv`:

```text
local_index,x,y,z
```

It is accepted only when `metadata.json` contains a `layout` object naming
`layout.csv`, its `kind`, `coordinate_space` and `units`. Rows must be complete,
finite and contiguous for every neuron. The file participates in the bundle
checksum. A stray layout file without provenance is rejected.

The loader rejects dataset/version/count mismatches, duplicate source IDs,
non-contiguous local indices, invalid edge endpoints, and incorrect edge counts.

## Codex CSV adapter

```bash
flylab-import-codex <neurons.csv> <connections.csv> <selected_ids.txt> \
  <output_dir> <dataset_id> <dataset_version> \
  [--minimum-synapses <count>]
```

`selected_ids.txt` contains one source neuron ID per line. The adapter writes the
induced subgraph: only connections whose pre- and post-synaptic IDs are both in
the selection are retained. Supported neuron-ID columns are `root_id` and `id`;
connection exports may use `pre_root_id`/`post_root_id`,
`pre_pt_root_id`/`post_pt_root_id`, or `source_root_id`/`target_root_id`.
Synapse weight aliases are `syn_count`, `synapse_count`, and `weight`.
When all three coordinate columns are present, the adapter also recognizes
`x/y/z`, `x_nm/y_nm/z_nm`, `soma_x/soma_y/soma_z`, or `pt_x/pt_y/pt_z` and
writes a provenance-labelled `layout.csv`. Missing or non-finite coordinates
for a selected neuron fail the import instead of silently falling back.
The importer streams the source CSV files, reports scanned/selected/filtered
row counts and keeps only the induced selected edges in memory. Quoted fields,
escaped quotes, UTF-8 BOM and Windows CRLF input are supported. Invalid or
non-finite weights fail the import. Use the optional positive threshold to
reduce weak connections, but record and justify it with the experiment.

## Inspect before execution

Validate an imported bundle before creating an experiment manifest:

```bash
flylab-inspect-bundle <output_dir> --steps 50
```

The JSON report contains the validated dataset/version/checksum, optional layout
provenance, graph and
weight statistics, cell-type/role counts, isolated-node count and lower-bound
CPU/CUDA memory estimates for the current reference engines. It verifies the
file contract; biological validity still requires a reviewed experiment.

## Synthetic scalability fixtures

Generate a deterministic non-scientific bundle when real exports are not yet
available:

```bash
flylab-generate-synthetic-bundle <output_dir> <neurons> <fan_out> [--seed N]
```

The generator refuses to overwrite an existing bundle and labels provenance as
`scientific_data: false`. Use it only with `flylab-inspect-bundle` and
`flylab-benchmark` for engineering measurements.

After validation and execution, the worker snapshots this topology into the
immutable `network.json` run artifact. The Windows client consumes that artifact
rather than reopening the original server-side bundle. See
[`VISUALIZATION.md`](VISUALIZATION.md).
