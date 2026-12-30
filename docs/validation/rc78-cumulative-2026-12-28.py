# SPDX-License-Identifier: MIT
"""Run with the RC78 headless C++ probe and the real attribute CLI. Synthetic files only."""
import csv
import io
import json
import os
from pathlib import Path
import runpy
import shutil
import struct
import sys
import tempfile
from zipfile import ZipFile

if len(sys.argv) != 3 or not __debug__:
    sys.exit('Use Python without -O: script.py PROBE scripts/export_text_point_attributes.py')
qa = runpy.run_path(str(Path(__file__).with_name('rc78-attribute-text-export-2026-12-28.py')))
run, sha, save, fixture, ply, split = (qa[k] for k in ('run', 'sha', 'save', 'fixture', 'ply', 'split'))
commands, probe, cli = (qa[k] for k in ('commands', 'PROBE', 'PYTHON'))


def defaults(folder):
    return [(folder / ('before' + suffix)).read_bytes() for suffix in ('.csv', '.xyz')]


def check_copy(folder, layers):
    # Move a copy of the saved package alone. The source CSV and workspace stay behind.
    dest = folder / '独立 移動'
    dest.mkdir()
    project = dest / 'コピー.gsw'
    shutil.copyfile(folder / 'points.gsw', project)
    before = project.read_bytes()
    ids = run(cli + [project, '--list'])['text_layer_candidates']
    assert [i['layer_id'] for i in ids] == [x['id'] for x in layers]
    results = []
    for i, layer in enumerate(layers):
        out = dest / f'属性 {i}.csv'
        receipt = run(commands(project, layer, out))
        assert receipt['layer_id'] == layer['id']
        assert receipt['source_ply_sha256'] == sha(ply(project, i))
        assert receipt['recorded_text_sha256'] == sha((folder/'source.csv').read_bytes())
        content = out.read_bytes()
        run(commands(project, layer, out), 'output')
        assert out.read_bytes() == content and not list(dest.glob('.gsw-attrs-*'))
        results.append((receipt, content))
    assert before == project.read_bytes() == (folder/'points.gsw').read_bytes()
    return results


def edited(folder, inverse):
    # Only the final, UNMAPPED Alpha column differs between two independent imports.
    rows = fixture('mm', 65535, True).splitlines()
    rows[0] += b',Alpha'
    for i in range(10):
        alpha = 0 if i == 0 else 255 if i == 2 else 107
        rows[i+1] += b',' + str(255-alpha if inverse else alpha).encode('ascii')
    data = b'\r\n'.join(rows)+b'\r\n'
    layers = save(folder, data, 65535, 'edit')
    assert len(layers) == 1 and layers[0]['removed'] == 2
    project = folder/'points.gsw'
    source = ply(project)
    with ZipFile(project) as z:
        obj = json.loads(z.read('project.json'))['sceneCollection']['objects'][0]
        assert obj['id'] == layers[0]['id']
        edit = z.read('data/.gsw/point-edits/' + obj['pointEditKey'] + '.bin')
        assert sha(edit) == obj['pointEditKey']
        assert edit[:16] == struct.pack('<8sQ', b'GSWEDIT1', 10)
        assert edit[16:48].hex() == sha(source) and edit[48:] == bytes([2, 1])
    (receipt, content), = check_copy(folder, layers)
    reader = csv.DictReader(io.StringIO(content.decode('ascii')))
    assert reader.fieldnames == ['X[mm]', 'Y[mm]', 'Z[mm]', 'text_red[0..65535]', 'text_green[0..65535]',
        'text_blue[0..65535]', 'text_color_valid', 'intensity', 'intensity_valid', 'ply_index_0']
    records = list(reader)
    keep = [0, 2, 3, 4, 5, 6, 7, 9]
    assert [int(row['ply_index_0']) for row in records] == keep
    assert [records[i]['text_color_valid'] for i in (0, 1)] == ['1', '0']
    assert [records[i]['intensity_valid'] for i in (0, 1)] == ['1', '0']
    restored = folder/'explicit'
    save(restored, content, 65535)
    header, raw = split(source, True, True)
    assert b'alpha' not in header.lower()
    assert split(ply(restored/'points.gsw'), True, True)[1] == [raw[j] for j in keep]
    assert (folder/'source.csv').read_bytes() == data
    return sha(data), sha(source), sha(content), list(map(sha, defaults(folder))), receipt['exported_points']


def main(root):
    os.environ['GSW_UNTITLED_ROOT'] = str(root/'workspaces')
    a, b = edited(root/'A', False), edited(root/'B', True)
    assert a[0] != b[0] and a[1:] == b[1:]
    crop = root/'two layers'
    layers = save(crop, fixture('cm', 255, True), 255, 'crop')
    assert len(layers) == 2 and layers[0]['id'] != layers[1]['id']
    (parent, pcsv), (child, ccsv) = check_copy(crop, layers)
    assert [parent['exported_points'], child['exported_points']] == [10, 5]
    assert parent['unit'] == child['unit'] == 'cm'
    parent_rows = list(csv.reader(io.StringIO(pcsv.decode('ascii'))))[1:]
    child_rows = list(csv.reader(io.StringIO(ccsv.decode('ascii'))))[1:]
    assert [row[:-1] for row in child_rows] == [parent_rows[i][:-1] for i in (0, 1, 2, 3, 5)]
    assert [int(row[-1]) for row in child_rows] == list(range(5))
    plain = root/'no flags'
    data = b'X[m],Y[m],Z[m],R,G,B,intensity\n1,2,3,0,0,0,-9999\n4,5,6,0,NA,99,NA\n'
    layers = save(plain, data, 255)
    m = layers[0]['meta']
    assert 'colorValidityColumnZeroBased' not in m and 'intensityValidityColumnZeroBased' not in m
    (receipt, content), = check_copy(plain, layers)
    assert content.splitlines()[1:] == [b'1,2,3,0,0,0,1,-9999,1,0', b'4,5,6,0,NA,99,0,NA,0,1']
    assert receipt['valid_colors'] == receipt['valid_intensities'] == 1
    return dict(source_table_sha256=[a[0], b[0]], working_ply_sha256=a[1], attribute_csv_sha256=a[2],
                ordinary_csv_xyz_sha256=a[3], kept_each=a[4], alpha_mapped=False,
                saved_deletion_indices=[1, 8], remapped_layers=2, two_layer_counts=[10, 5],
                package_only_copies=4, same_name_refusals=5, unflagged_finite_value_kept_valid=True)


with tempfile.TemporaryDirectory() as work:
    print(json.dumps(main(Path(work).resolve()), indent=2))
