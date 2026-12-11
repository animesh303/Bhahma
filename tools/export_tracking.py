#!/usr/bin/env python3
# Copyright 2026 The Bhahma Authors.
"""Exports specs/TRACKING.md as a CSV for the progress dashboard.

Usage: python tools/export_tracking.py [out.csv]   (default out/tracking.csv)

One row per task with its milestone scope and spec area. Upload the file to
the "Bhahma build progress" dashboard to refresh it.
"""

import csv
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
AREAS = {
    'BUILD': 'Build system',
    'LEAN': 'Lean defaults',
    'NAV': 'Navigation UI',
    'COMPAT': 'Chrome compatibility',
    'CONT': 'AWS containers',
    'PAL': 'AWS palette and omnibox',
    'PANEL': 'AWS side panel',
    'GUARD': 'AWS guardrails',
    'PKG': 'Packaging and release',
}


def cells(line):
    return [c.strip() for c in line.strip().strip('|').split('|')]


def main(argv):
    out = pathlib.Path(argv[1]) if len(argv) > 1 else ROOT / 'out' / 'tracking.csv'
    text = (ROOT / 'specs' / 'TRACKING.md').read_text(encoding='utf-8')
    scopes, tasks, section = {}, [], None
    for line in text.splitlines():
        if line.startswith('## '):
            section = line[3:].strip()
            continue
        if not line.startswith('|') or line.startswith('|---'):
            continue
        row = cells(line)
        if section == 'Milestone summary' and row[0].startswith('M') and row[0][1:].isdigit():
            scopes[row[0]] = row[1]
        elif section == 'Tasks' and row[0] != 'Task':
            task, title, satisfies, milestone, status, evidence, notes = (row + [''] * 7)[:7]
            prefix = task.split('-')[0]
            tasks.append({
                'task': task,
                'title': title,
                'area': AREAS.get(prefix, prefix),
                'milestone': milestone,
                'milestone_scope': '',
                'status': status,
                'satisfies': satisfies,
                'evidence': evidence,
                'notes': notes,
            })
    for t in tasks:
        t['milestone_scope'] = scopes.get(t['milestone'], '')
    out.parent.mkdir(parents=True, exist_ok=True)
    with out.open('w', encoding='utf-8', newline='') as f:
        w = csv.DictWriter(f, fieldnames=list(tasks[0].keys()))
        w.writeheader()
        w.writerows(tasks)
    print(f'{len(tasks)} tasks -> {out}')


if __name__ == '__main__':
    main(sys.argv)
