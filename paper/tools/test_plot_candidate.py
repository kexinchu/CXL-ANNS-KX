#!/usr/bin/env python3
"""Renderer contract tests: smoke, separation of frontier and original runs, and fonts.

Every test stages a throwaway copy of the audited evidence tree and runs
the renderer there; the audited CSVs under evidence/ are never modified.
"""
import csv
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EXPECTED = [
    'frontier-closed-t2i-throughput.pdf', 'frontier-closed-yfcc-throughput.pdf',
    'frontier-closed-laion-throughput.pdf', 'frontier-closed-t2i-latency.pdf',
    'frontier-closed-yfcc-latency.pdf', 'frontier-closed-laion-latency.pdf',
    'wise-ablation-p99.pdf', 'wise-ablation-throughput.pdf',
    'wise-ablation-legend.pdf', 'batching-ablation-t2i.pdf',
    'batching-ablation-yfcc.pdf', 'batching-ablation-laion.pdf',
    'figure10a-placement.pdf', 'figure10b-traffic.pdf',
    'figure10c-extents.pdf', 'hide-cache-throughput.pdf', 'hide-cache-latency.pdf',
    'mot-cliff.pdf',
]


def stage(tmp: Path) -> None:
    for d in ('tools', 'evidence'):
        shutil.copytree(ROOT / d, tmp / d)
    (tmp / 'figs').mkdir()


def run_renderer(tmp: Path, *names) -> subprocess.CompletedProcess:
    return subprocess.run([sys.executable, str(tmp / 'tools' / 'plot_candidate.py'), *names],
                          capture_output=True, text=True, cwd=tmp)


def test_renders_all_panels_from_audited_csv():
    with tempfile.TemporaryDirectory() as t:
        tmp = Path(t)
        stage(tmp)
        r = run_renderer(tmp)
        assert r.returncode == 0, r.stderr
        missing = [n for n in EXPECTED if not (tmp / 'figs' / n).exists()]
        assert not missing, f'missing outputs: {missing}'


def test_frontier_sources_are_separate():
    with tempfile.TemporaryDirectory() as t:
        tmp = Path(t)
        stage(tmp)
        # The supplement can be rebuilt with the original evidence alone.
        nvme = tmp / 'evidence' / 'frontier-closed.csv'
        nvme.rename(tmp / 'hold.csv')
        r = run_renderer(tmp, 'frontier-q2')
        assert r.returncode == 0, r.stderr
        figs = tmp / 'figs'
        old = {p: p.read_bytes() for p in figs.glob('frontier-*.pdf')}
        assert len(old) == 6
        assert not list(figs.glob('frontier-closed-*.pdf'))
        (tmp / 'hold.csv').rename(nvme)
        # The new sweep must also render with no original q2 rows.
        path = tmp / 'evidence' / 'evaluation.csv'
        with path.open() as f:
            reader = csv.DictReader(f)
            keep = [row for row in reader if row['phase'] != 'q2']
        with path.open('w', newline='') as f:
            writer = csv.DictWriter(f, reader.fieldnames)
            writer.writeheader()
            writer.writerows(keep)
        r = run_renderer(tmp, 'frontier')
        assert r.returncode == 0, r.stderr
        assert all(p.read_bytes() == data for p, data in old.items())
        panels = list(figs.glob('frontier-closed-*.pdf'))
        assert len(panels) == 6
        for panel in panels:
            text = subprocess.check_output(['pdftotext', str(panel), '-'], text=True)
            for label in ('Demand', 'PipeANN', 'CommitANN', 'Recall@10'):
                assert text.count(label) == 1, panel
            assert 'Single-slot' not in text


def test_figures_embed_times_family_font():
    with tempfile.TemporaryDirectory() as t:
        tmp = Path(t)
        stage(tmp)
        r = run_renderer(tmp)
        assert r.returncode == 0, r.stderr
        fonts = subprocess.run(['pdffonts', str(tmp / 'figs' / 'mot-cliff.pdf')],
                               capture_output=True, text=True).stdout
        times_family = ('TeXGyreTermes', 'LiberationSerif', 'NimbusRoman', 'Times')
        assert any(name in fonts for name in times_family), fonts
        assert 'DejaVu' not in fonts, fonts


if __name__ == '__main__':
    for name, fn in sorted(globals().items()):
        if name.startswith('test_'):
            fn()
            print('PASS', name)
