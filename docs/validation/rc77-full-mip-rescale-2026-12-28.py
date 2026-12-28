# SPDX-License-Identifier: MIT
"""CPU-only synthetic acceptance. Run with mip-source and a NEW scratch directory."""
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
from types import SimpleNamespace

import numpy as np
from PIL import Image
from plyfile import PlyData, PlyElement

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from native.backend.camera_admission import admit_locked_dataset
from native.backend.camera_dataset import load_camera_dataset, write_camera_dataset
from native.backend.camera_scale_export import export_recorded_ply, inspect_coordinate_metadata
from native.backend.tests.test_scale_constraints import distance, request
from native.tests.verify_full_mip_selection import SyntheticWidths, digest, read, snapshot, write
from native.worker.canonical_training import prepare_training_dataset, training_contract, transform_points
from native.worker.gsw_worker import publish_training_delivery
from native.worker.quality_export import export_mip_checkpoint


def cameras(folder, offset=0):
    folder.mkdir()
    views = []
    for i, split in enumerate(('train', 'train', 'val', 'test')):
        image = folder / f'{i}.png'
        Image.new('RGB', (16, 12), (10+i+offset, 20, 30)).save(image)
        pose = np.eye(4)
        pose[:3, 3] = [i-1., 0., -4.]
        views.append(dict(view_id=f'v{i}', image_path=image.name, split=split, c2w_opencv=pose.tolist(),
                          pixel_coordinates='pixel_border', K=[[12. + (offset if split == 'test' else 0.), 0., 8.], [0., 13., 6.], [0., 0., 1.]]))
    manifest = folder / 'camera_dataset.json'
    write_camera_dataset(dict(schema='gsw.camera_dataset/1', pose_policy='locked', source={'kind': 'manual'},
        scale=dict(status='source_declared', source_unit='m', meters_per_unit=1.,
                   evidence=[dict(kind='source_declaration', source='synthetic')]),
        views=views, initialization=dict(kind='random', seed=7, count=16, frame='source',
            bounds=[[-.5, -.5, -.5], [.5, .5, .5]])), manifest)
    write_camera_dataset(load_camera_dataset(folder), manifest)
    return admit_locked_dataset(folder)['dataset']


def make_bundle(folder, source):
    prepared = prepare_training_dataset(source)
    norm = prepared['transforms']['canonical_to_training']
    xyz = transform_points(norm, [[0., 0., 0.], [0., 0., .25]])
    path = folder / 'point_cloud/iteration_64/point_cloud.ply'
    path.parent.mkdir(parents=True)
    names = 'x y z opacity f_dc_0 f_dc_1 f_dc_2 scale_0 scale_1 scale_2 rot_0 rot_1 rot_2 rot_3'
    data = np.zeros(2, dtype=[(name, '<f4') for name in names.split()] + [('label', '<u2')])
    data['x'], data['y'], data['z'] = xyz.T
    data['rot_0'], data['label'], data['f_dc_0'] = 1., [17, 29], [.1, -.2]
    PlyData([PlyElement.describe(data, 'vertex')], byte_order='<').write(path)
    contract = dict(training_contract(prepared), backend='3dgs', ply_sha256=digest(path))
    write(path.with_suffix('.camera-scale.json'), contract)
    # Both training cameras see both points. Y=0 and 12*sqrt(1+(X/Z)^2) < 13,
    # so the largest pinhole Jacobian singular value here is exactly 13/Z.
    widths = SyntheticWidths()
    widths.values = (np.sqrt(.2)*norm['s']*np.array([[4.], [4.25]])/13.).astype('<f4')

    def preview(target):
        data2 = data.copy()
        sigma = np.hypot(1., widths.values[:, 0].astype(float))
        alpha = .5 / sigma**3
        for i in range(3):
            data2[f'scale_{i}'] = np.log(sigma)
        data2['opacity'] = np.log(alpha / (1.-alpha))
        PlyData([PlyElement.describe(data2, 'vertex')], byte_order='<').write(target)

    # Synthetic controller and explicit fixture identifiers, no trained model or kernel.
    controller = SimpleNamespace(scene=SimpleNamespace(model_path=str(folder)), mip=SimpleNamespace(widths=widths),
        plan={'plan_hash': hashlib.sha256(b'synthetic-plan-only').hexdigest()},
        kernel={'buildSha256': hashlib.sha256(b'synthetic-kernel-only').hexdigest()},
        emit=None, preview_model=lambda: SimpleNamespace(save_ply=preview))
    fused = Path(export_mip_checkpoint(controller, 64))
    original = snapshot(path.parent)
    receipt = publish_training_delivery(folder, 64)
    assert receipt['export_status'] == 'ready' and original == snapshot(path.parent), receipt.get('reason')
    return path, fused, Path(receipt['model_path']), norm['s']


def review(probe, folder, expected=True, iteration=64):
    run = subprocess.run([probe, str(iteration), folder], capture_output=True, timeout=30)
    answer = json.loads(run.stdout)
    assert run.returncode == (0 if expected else 2), answer
    assert answer['model_rescale_supported'] is False and answer['quality_verified'] is False
    if expected:
        assert answer['status'] == 'selected_existing_delivery'
    else:
        assert answer['status'] == 'unverified_or_incomplete' and 'input_data_identity' not in answer
    return answer

def scale(work, name, operation, flag, source, *args, error=None):
    target = work / (name + '.json')
    assert not target.exists()
    cmd = [sys.executable, '-B', ROOT/'native/worker/scale_constraints.py',
           '--operation', operation, flag, source, '--report', target, *args]
    run = subprocess.run(cmd, input=b'', capture_output=True, timeout=30, cwd=ROOT)
    result = json.loads(run.stdout.splitlines()[-1])
    if error:
        assert run.returncode == 2 and result['code'] == error and not target.exists(), result
        return None
    assert run.returncode == 0 and result['success'] and result['reportSha256'] == digest(target), result
    return read(target)


def solve(work, name, flag, source, identity):
    measurement = work / (name + '-request.json')
    write(measurement, request({'data_identity': identity}, [distance(reference_distance=2.)]))
    args = ['--expected-identity', identity, '--request', measurement]
    solution = scale(work, name+'-solve', 'solve', flag, source, *args)
    assert solution['source_to_metric']['s'] == .5 and solution['model_geometry_accuracy'] == 'not_measured'
    return solution, args + ['--expected-solution-sha256', solution['solution_sha256']]


def dataset_only(work, source, other, identity, model_solution):
    scale(work, 'other', 'inspect', '--dataset', other, '--expected-identity', identity,
          error='camera_data_identity_mismatch')
    original = scale(work, 'matched', 'inspect', '--dataset', source, '--expected-identity', identity)
    assert original['data_identity'] == identity
    solution, args = solve(work, 'source', '--dataset', source, identity)
    # The same numeric factor solved against a PLY cannot stand in for this solution.
    wrong = work/'stale-not-created'
    assert solution['solution_sha256'] != model_solution
    scale(work, 'stale', 'create-version', '--dataset', source, *args[:-1], model_solution,
          '--output-directory', wrong, error='scale_constraints_solution_mismatch')
    assert not wrong.exists() and solution['independent_checks']['status'] == 'not_provided'
    occupied, new = work/'occupied', work/'縮尺 新規'
    occupied.mkdir()
    (occupied/'kept.txt').write_bytes(b'unchanged')
    before = snapshot(occupied)
    scale(work, 'conflict', 'create-version', '--dataset', source, *args, '--output-directory', occupied,
          error='camera_scale_output_exists')
    assert snapshot(occupied) == before
    published = scale(work, 'fresh', 'create-version', '--dataset', source, *args, '--output-directory', new)
    assert published == solution
    created = admit_locked_dataset(new)['dataset']
    assert created['data_identity'] != identity and created['scale']['status'] == 'constraint_derived'
    trace = created['scale']['derivation']
    assert trace['input_manifest']['data_identity'] == identity and trace['solution'] == solution
    assert digest(new/trace['input_manifest']['path']) == trace['input_manifest']['sha256']
    for a, b in zip(original['views'], created['views'], strict=True):
        for key in ('view_id', 'image_path', 'source_c2w_opencv', 'K', 'split', 'sha256'):
            assert a[key] == b[key]
        assert digest(new/b['image_path']) == digest(source/a['image_path']) == a['sha256']
        np.testing.assert_allclose(np.array(b['c2w_opencv'])[:3, 3], np.array(a['c2w_opencv'])[:3, 3]*.5)
    moved = work/'moved'
    shutil.copytree(new, moved)
    assert admit_locked_dataset(moved, expected_identity=created['data_identity'])['dataset'] == created
    scale(work, 'wrong-version', 'inspect', '--dataset', new, '--expected-identity', identity,
          error='camera_data_identity_mismatch')
    ready = prepare_training_dataset(moved)
    assert ready['input_data_identity'] == created['data_identity'] and not list(new.rglob('*.ply'))
    # Re-normalization cancels the factor for this fixture. Never multiply f.npy
    # by a metric correction without establishing the actual training frame.
    previous = prepare_training_dataset(source)
    s0, s1 = [p['transforms']['canonical_to_training']['s'] for p in (previous, ready)]
    np.testing.assert_allclose(s1*.5, s0, rtol=1e-12)
    for a, b in zip(previous['views'], ready['views'], strict=True):
        np.testing.assert_allclose(a['training_c2w_opencv'], b['training_c2w_opencv'], atol=1e-12)
    return created['data_identity'], solution['solution_sha256'], [s0, s1]


def numeric_checks(work, raw, fused, delivery, normalization, data, receipt):
    widths = np.load(fused.with_name('f.npy'), allow_pickle=False)
    manifest = read(fused.with_name('bundle.json'))
    assert widths.shape == (2, 1) and widths.dtype == np.dtype('<f4')
    assert hashlib.sha256(widths.tobytes()).hexdigest() == manifest['binding']['filter_widths_values_sha256']
    assert digest(fused.with_name('f.npy')) == receipt['widths_file_sha256']
    assert receipt['raw_sha256'] == digest(raw) == digest(fused.with_name('raw.ply'))
    assert receipt['fused_sha256'] == digest(fused) != digest(raw) and receipt['delivery_sha256'] == digest(delivery)
    for k in ('plan_hash', 'kernel_build_sha256'):
        assert receipt[k] == manifest['binding'][k]
    old = PlyData.read(raw, mmap=False)['vertex'].data
    expected = np.array([[0., 0., 0.], [0., 0., .25]])
    sigma = np.sqrt(1.+widths[:, 0].astype(float)**2)
    cm = work/'in-cm.ply'
    export_recorded_ply(fused, cm, mode='metric', output_unit='cm')
    for path, multiplier in ((fused, None), (delivery, 1.), (cm, 100.)):
        meta = inspect_coordinate_metadata(path)
        assert meta['input_data_identity'] == data['data_identity']
        quality = meta['quality']
        assert quality['quality_accepted'] is False and quality['raw_source_sha256'] == digest(raw)
        out = PlyData.read(path, mmap=False)['vertex'].data
        for prop in ('rot_0', 'rot_1', 'rot_2', 'rot_3', 'label', 'f_dc_0', 'f_dc_1', 'f_dc_2'):
            np.testing.assert_array_equal(out[prop], old[prop])
        np.testing.assert_allclose(1/(1+np.exp(-out['opacity'].astype(float))), .5/sigma**3, rtol=1e-6)
        for i in range(3):
            np.testing.assert_allclose(np.exp(out[f'scale_{i}']), sigma*(multiplier/normalization if multiplier else 1.), rtol=1e-6)
        if multiplier is None:
            continue
        assert quality['source_filter_widths_sha256'] == receipt['widths_file_sha256']
        assert quality['derived_from_fused_sha256'] == digest(fused)
        np.testing.assert_allclose(np.stack([out[n] for n in 'xyz'], axis=1), expected*multiplier, atol=1e-7*multiplier)
        cameras_out = read(Path(meta['camera_path']))
        np.testing.assert_allclose(cameras_out['clipping']['znear'], .2*multiplier/normalization)
        for a, b in zip(data['views'], cameras_out['views'], strict=True):
            pose = np.array(a['c2w_opencv'])
            pose[:3, 3] *= multiplier
            np.testing.assert_allclose(b['c2w_opencv'], pose, atol=1e-10)
            assert b['K'] == a['K'] and b['view_id'] == a['view_id'] and b['split'] == a['split']
    return widths[:, 0].tolist()


def run(probe, work):
    work.mkdir()
    inputs = work/'fixtures'
    inputs.mkdir()
    source, other = inputs/'原图 相機', inputs/'other'
    data = cameras(source)
    cameras(other, 1)
    original = inputs/'pack'
    raw, fused, delivery, norm = make_bundle(original, source)
    donor = inputs/'donor'
    _, _, second, _ = make_bundle(donor, other)
    moved = inputs/'移動 複製'
    shutil.copytree(original, moved)
    bad = []
    for n, (piece, replacement) in enumerate((
        (fused.with_name('bundle.json'), None), (fused.with_name('f.npy'), None),
        (delivery.with_suffix('.quality.json'), None), (fused.with_name('raw.ply'), None),
        (delivery.with_suffix('.cameras.json'), second.with_suffix('.cameras.json')),
        (delivery.with_suffix('.quality.json'), second.with_suffix('.quality.json')))):
        target = inputs/f'case-{n}'
        shutil.copytree(original, target, ignore=lambda p, names: [piece.name] if Path(p) == piece.parent else [])
        if replacement:
            assert digest(replacement) != digest(piece)
            shutil.copyfile(replacement, target/piece.relative_to(original))
        bad.append(target)
    before = snapshot(inputs)
    result = review(probe, original)
    assert review(probe, moved) == result and review(probe, donor)['input_data_identity'] != result['input_data_identity']
    for item in bad:
        review(probe, item, False)
    review(probe, original, False, 65)
    widths = numeric_checks(work, raw, fused, delivery, norm, data, result)
    for name, model, code in (
            ('raw', raw, 'model_scale_unsupported_sidecar'),
            ('fused', fused, 'model_scale_unsupported_sidecar'),
            ('no-quality', bad[2]/delivery.relative_to(original), 'quality_mip_sidecar_required'),
            ('delivered', delivery, 'model_scale_unsupported_sidecar')):
        entry = scale(work, name, 'inspect', '--model', model)
        model_solution, args = solve(work, name, '--model', model, entry['data_identity'])
        dest = work/(name+'-not-created')
        scale(work, name+'-reject', 'create-version', '--model', model, *args, '--output-directory', dest,
              error=code)
        assert not dest.exists()
    new_id, solution, scales = dataset_only(work, source, other, result['input_data_identity'],
                                            model_solution['solution_sha256'])
    assert snapshot(inputs) == before and review(probe, original) == result
    print(json.dumps(dict(source=result, new_dataset_identity=new_id, solution_sha256=solution,
        canonical_to_training=scales, widths_training=widths, unchanged_fixture_files=len(before), incomplete_or_mismatched=len(bad),
        model_versions_created=0, dataset_versions_created=1), sort_keys=True))


if __name__ == '__main__':
    if not __debug__ or len(sys.argv) != 3:
        sys.exit('Use Python without -O: script.py MIP_SOURCE NEW_SCRATCH_DIRECTORY')
    run(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).absolute())
