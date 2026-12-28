# SPDX-License-Identifier: MIT
"""Run from the source root with python -B -m native.tests.verify_full_mip_selection PROBE NEW_DIR.

The executable must be the local build of TrainingDeliveryReceiptProbe.cpp.
The directory must be new and is retained. No training, rendering or user data.
"""
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
from types import SimpleNamespace

import numpy as np
from plyfile import PlyData, PlyElement

from native.backend.camera_scale_export import export_recorded_ply, inspect_coordinate_metadata
from native.worker.gsw_worker import publish_training_delivery
from native.worker.quality_export import export_mip_checkpoint


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def snapshot(root):
    return {str(p.relative_to(root)): digest(p) for p in root.rglob('*') if p.is_file()}


def read(path):
    return json.loads(path.read_bytes())


def write(path, data):
    path.write_text(json.dumps(data, sort_keys=True), encoding='utf-8')


class SyntheticWidths:
    """Only the CPU array access used by the producer. No tensor runtime."""
    def __init__(self):
        self.values = np.array([[.25], [.5]], dtype='<f4')

    def detach(self):
        return self

    def cpu(self):
        return self

    def numpy(self):
        return self.values


def publish(output, rotated=False, mode='auto'):
    folder = output / 'point_cloud/iteration_64'
    folder.mkdir(parents=True)
    raw = folder / 'point_cloud.ply'
    names = 'x y z opacity f_dc_0 f_dc_1 f_dc_2 scale_0 scale_1 scale_2 rot_0 rot_1 rot_2 rot_3'
    data = np.zeros(2, dtype=[(name, '<f4') for name in names.split()] + [('label', '<u2')])
    data['x'], data['z'], data['rot_0'], data['label'] = [1., -3.], [2., 4.], 1., [17, 29]
    PlyData([PlyElement.describe(data, 'vertex')], byte_order='<').write(raw)
    unit = np.eye(3).tolist()
    rotation = [[0., -1., 0.], [1., 0., 0.], [0., 0., 1.]] if rotated else unit
    view = dict(view_id='A', split='train', image_path='synthetic.png', width=32, height=24,
                K=[[26., 0., 16.], [0., 26., 12.], [0., 0., 1.]], projection_model='PINHOLE',
                pixel_coordinates='pixel_border', c2w_opencv=np.eye(4).tolist())
    view['c2w_opencv'][0][3] = 3.
    identity = hashlib.sha256(json.dumps(rotation).encode('ascii')).hexdigest()
    contract = dict(schema='gsw.training_camera_contract/1', backend='3dgs', pose_policy='locked',
        input_data_identity=identity, ply_sha256=digest(raw), views=[view],
        clipping=dict(znear=.2, zfar=400., frame='training'),
        scale=dict(status='source_declared', source_unit='cm', canonical_unit='m', meters_per_unit=.01,
                   evidence=[dict(kind='source_declaration', source='generated')]),
        transforms=dict(source_to_canonical=dict(s=.01, R=unit, t=[0., 0., 0.],
            input_frame='source', output_frame='canonical', applied=True),
            canonical_to_training=dict(s=2., R=rotation, t=[10., -6., 3.],
            input_frame='canonical', output_frame='training', applied=True)))
    write(raw.with_suffix('.camera-scale.json'), contract)
    widths = SyntheticWidths()

    def save_preview(path):
        # Analytic example for unit scales and opacity 1/2.
        preview = data.copy()
        sigma = np.sqrt(1. + widths.values[:, 0] ** 2)
        alpha = .5 / sigma ** 3
        for i in range(3):
            preview['scale_' + str(i)] = np.log(sigma)
        preview['opacity'] = np.log(alpha / (1. - alpha))
        PlyData([PlyElement.describe(preview, 'vertex')], byte_order='<').write(path)

    controller = SimpleNamespace(scene=SimpleNamespace(model_path=str(output)),
        mip=SimpleNamespace(widths=widths), plan={'plan_hash': 'a' * 64},
        kernel={'buildSha256': 'b' * 64}, emit=None,
        preview_model=lambda: SimpleNamespace(save_ply=save_preview))
    fused = Path(export_mip_checkpoint(controller, 64))
    assert read(fused.with_name('bundle.json'))['files']['model.ply'] == digest(fused)
    if mode != 'auto':
        target = output / '.gsw-deliveries/i64/model.metric-m.ply'
        target.parent.mkdir(parents=True)
        export_recorded_ply(fused, target, mode=mode, output_unit='m')
    inputs = snapshot(folder)
    result = publish_training_delivery(output, 64)
    assert result['training_status'] == 'done' and result['export_status'] == 'ready', result.get('reason')
    assert result['already_available'] == (mode != 'auto') and inputs == snapshot(folder)
    assert result['report']['input_sha256'] == digest(fused) != digest(raw)
    meta = inspect_coordinate_metadata(result['model_path'])
    assert meta['quality']['raw_source_sha256'] == digest(raw)
    assert meta['quality']['quality_accepted'] is False
    assert read(Path(meta['camera_path']))['views'][0]['c2w_opencv'][0][3] == 3.
    assert digest(Path(result['quality_sidecar_path'])) == result['report']['quality_reference']['sha256']
    assert read(output / 'model-delivery.json') == result
    return output

def check(probe, directory):
    directory.mkdir()
    good = [publish(directory / (mode + str(int(rotated))), rotated, mode)
            for rotated in (False, True) for mode in ('auto', 'metric', 'canonical')]
    base, other = good[0], good[3]
    original = snapshot(directory)
    moved = directory / '移動済 合成'
    shutil.copytree(base, moved)
    good.append(moved)
    assert snapshot(moved) == snapshot(base)
    source = read(base / 'model-delivery.json')
    raw = Path(source['internal_model_relative_path'])
    fused = Path(source['fused_internal_model_relative_path'])
    output = Path(source['model_relative_path'])
    manifest = fused.with_name('bundle.json')
    bad = []

    def variant(name, omit=None):
        target = directory / name
        # Copy only; even the incomplete examples leave every source intact.
        shutil.copytree(base, target, ignore=lambda folder, names: [
            n for n in names if Path(folder) / n == base / omit
        ] if omit else [])
        bad.append(target)
        return target

    for p in (raw, fused, fused.with_name('raw.ply'), output, fused.with_name('f.npy')):
        path = variant('different-bytes-' + p.name) / p
        data = path.read_bytes()
        path.write_bytes(data[:-1] + bytes([data[-1] ^ 1]))

    for name, p in [('raw', raw), ('snapshot', fused.with_name('raw.ply')),
                    ('fused', fused), ('delivered', output)]:
        camera = p.with_suffix('.camera-scale.json')
        target = variant('foreign-metadata-' + name) / camera
        donor = Path(read(other / 'model-delivery.json')['fused_internal_model_relative_path'])
        donor = donor.parent / p.name if p.parent == fused.parent else p
        replacement = other / donor.with_suffix('.camera-scale.json')
        assert target.read_bytes() != replacement.read_bytes()
        shutil.copyfile(replacement, target)
        q = variant('wrong-quality-' + name) / p.with_suffix('.quality.json')
        write(q, dict(read(q), plan_hash='d' * 64))

    for name, p in [('manifest', manifest), ('width', fused.with_name('f.npy')),
                    ('raw-quality', raw.with_suffix('.quality.json')),
                    ('fused-quality', fused.with_suffix('.quality.json')),
                    ('quality', output.with_suffix('.quality.json')),
                    ('camera', output.with_suffix('.cameras.json'))]:
        variant('missing-' + name, p)
    camera = variant('foreign-camera') / output.with_suffix('.cameras.json')
    write(camera, dict(read(camera), input_data_identity='e' * 64))
    m = variant('wrong-manifest') / manifest
    write(m, dict(read(m), identity='f' * 64))
    for key, value in [('fused_internal_model_relative_path', raw.as_posix()),
                       ('quality_sidecar_relative_path', fused.with_suffix('.quality.json').as_posix()),
                       ('camera_relative_path', raw.with_suffix('.camera-scale.json').as_posix()),
                       ('export_status', 'failed')]:
        p = variant('receipt-' + key) / 'model-delivery.json'
        write(p, dict(read(p), **{key: value}))
    history = variant('wrong-provenance')
    meta = history / output.with_suffix('.quality.json')
    changed = read(meta)
    changed['coordinate_provenance']['source_quality_sha256'] = digest(base / raw.with_suffix('.quality.json'))
    write(meta, changed)

    def run(status, items, iteration=64):
        subprocess.run([probe, str(iteration), status, *items], check=True, timeout=30)

    before = snapshot(directory)
    run('select', good)
    run('skip', good, 63)
    run('skip', bad)
    assert snapshot(directory) == before
    assert all(before[k] == h for k, h in original.items())
    print('ready:', len(good), 'wrong iteration:', len(good), 'incomplete or mismatched:', len(bad),
          'files intact:', len(before))


if __name__ == '__main__':
    if len(sys.argv) != 3 or not __debug__:
        raise SystemExit(__doc__)
    check(Path(sys.argv[1]).resolve(strict=True), Path(sys.argv[2]).resolve())
