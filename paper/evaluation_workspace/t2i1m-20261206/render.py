#!/usr/bin/env python3
"""Render only bundled, authenticated results; never launch an experiment."""
import csv
import hashlib
import json
import math
from pathlib import Path
from statistics import median

import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.lines import Line2D
from matplotlib.patches import Patch, Rectangle

ROOT = Path(__file__).resolve().parent
plt.rcParams.update({
    'font.family': 'DejaVu Serif', 'font.size': 9,
    'axes.labelsize': 9, 'axes.titlesize': 10,
    'xtick.labelsize': 8, 'ytick.labelsize': 8, 'legend.fontsize': 8,
    'pdf.fonttype': 42, 'ps.fonttype': 42, 'svg.fonttype': 'none',
    'axes.spines.top': False, 'axes.spines.right': False,
})
COLORS = {'base':'#667085','cache':'#0072B2','prefetch':'#D55E00','both':'#009E73'}
LABELS = {'base':'Base','cache':'Cache','prefetch':'Prefetch','both':'Both'}
OUTPUTS = []


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def read(name):
    with (ROOT/'data'/name).open() as stream:
        return list(csv.DictReader(stream))


def write_csv(name, rows):
    path = ROOT/'tables'/name
    with path.open('w',newline='') as stream:
        writer=csv.DictWriter(stream,fieldnames=list(rows[0]))
        writer.writeheader();writer.writerows(rows)
    OUTPUTS.append(path)


def save(fig, name):
    for extension in ('pdf','svg','png'):
        path=ROOT/'figures'/(name+'.'+extension)
        fig.savefig(path,dpi=220,facecolor='white')
        OUTPUTS.append(path)
    plt.close(fig)


def cxl_mechanisms():
    paired=read('cxlanns-paired.csv');runs=read('cxlanns-runs.csv')
    assert len(paired)==len(runs)==20
    by_id={r['run_id']:r for r in runs}
    assert len(by_id)==20 and all(r['status']=='valid' for r in runs)
    aggregate=json.loads((ROOT/'provenance/cxlanns-aggregate.json').read_text())
    for p in paired:
        original=by_id[p['run_id']];base=by_id[p['paired_base']]
        assert original['seed']==base['seed']==p['seed']
        for metric in ('qps','p99_ms','recall_at_10'):
            assert float(p[metric])==float(original[metric])
        assert float(p['recall_at_10'])==.95032
        assert math.isclose(float(p['qps_ratio']),float(original['qps'])/float(base['qps']),abs_tol=1e-14)
        assert math.isclose(float(p['p99_ratio']),float(original['p99_ms'])/float(base['p99_ms']),abs_tol=1e-14)
    summaries=[]
    for variant in COLORS:
        rows=[r for r in paired if r['variant']==variant]
        assert sorted(int(r['seed']) for r in rows)==[42,43,44,45,46]
        q=median(float(r['qps']) for r in rows)
        latency=median(float(r['p99_ms']) for r in rows)
        qr=median(float(r['qps_ratio']) for r in rows)
        pr=median(float(r['p99_ratio']) for r in rows)
        assert q==aggregate['variants'][variant]['median_qps']
        assert latency==aggregate['variants'][variant]['median_p99_ms']
        if variant!='base':
            assert qr==aggregate['paired_vs_base'][variant]['median_qps_ratio']
            assert pr==aggregate['paired_vs_base'][variant]['median_p99_ratio']
        summaries.append(dict(variant=variant,repeats=5,recall_at_10=.95032,
            median_qps=q,median_p99_ms=latency,median_paired_qps_ratio=qr,
            median_paired_p99_ratio=pr,paired_qps_change_percent=100*(qr-1),
            paired_p99_change_percent=100*(pr-1)))
    write_csv('cxlanns-summary.csv',summaries)
    fig,axes=plt.subplots(1,2,figsize=(7.0,3.0))
    fig.subplots_adjust(left=.09,right=.985,top=.78,bottom=.27,wspace=.34)
    fig.suptitle('CXL-ANNS software mechanisms on T2I-1M',y=.97,fontsize=11)
    for ax,metric,title,limits,ticks in zip(axes,['qps_ratio','p99_ratio'],
            ['(a) Throughput: higher is better','(b) P99 latency: lower is better'],
            [(.990,1.065),(.945,1.015)],[[1,1.02,1.04,1.06],[.95,.97,.99,1.01]]):
        for x,variant in enumerate(COLORS):
            values=[float(r[metric]) for r in sorted(paired,key=lambda r:int(r['seed'])) if r['variant']==variant]
            mid=median(values)
            ax.scatter([x+j for j in [-.13,-.065,0,.065,.13]],values,s=23,
                       color=COLORS[variant],edgecolors='white',linewidths=.35,zorder=3)
            ax.plot([x-.21,x+.21],[mid,mid],color='#17243A',lw=2.0,zorder=4)
            ax.text(x,max(values)+.004,f'{mid:.3f}',ha='center',fontsize=8)
        ax.axhline(1,color='.5',lw=.8,ls='--');ax.grid(axis='y',color='.91',lw=.6)
        ax.set_xticks(range(4),[LABELS[v] for v in COLORS]);ax.set_ylim(*limits);ax.set_yticks(ticks)
        ax.set_xlim(-.5,3.5);ax.set_ylabel('Variant / paired Base');ax.set_title(title)
    fig.legend(handles=[Line2D([],[],marker='o',lw=0,color='.45',label='One paired repetition'),
                        Line2D([],[],lw=2,color='#17243A',label='Median of five ratios')],
               loc='lower center',bbox_to_anchor=(.5,.055),ncol=2,frameon=False)
    fig.text(.5,.01,'T2I-1M; one search thread; one active query; Recall@10 = 0.95032',ha='center',fontsize=8)
    save(fig,'cxlanns-mechanisms')
    return summaries


def calibrations():
    v=read('vamana-calibration.csv');p=read('pipeann-calibration.csv');h=read('hnswpq-calibration.csv')
    assert [int(r['L']) for r in v]==[50,100,200,400,800,1600]
    assert [int(r['l_search']) for r in p]==[50,100,200,400,800,1600]
    assert len(h)==11 and len({(r['r'],r['ef_search']) for r in h})==11
    for rows,hitfield in [(v,'hits'),(p,'hits'),(h,'top10_hits')]:
        assert all(int(r['queries'])==2000 and float(r['recall_at_10'])==int(r[hitfield])/20000 for r in rows)
    assert sum(r['recall_gate_passed']=='True' for r in h)==6
    fig,axes=plt.subplots(1,2,figsize=(7.0,2.9),sharey=True)
    fig.subplots_adjust(left=.075,right=.985,top=.85,bottom=.25,wspace=.20)
    for ax,rows,key,title,color,selected in zip(axes,[v,p],['L','l_search'],
            ['(a) Vamana/PQ','(b) Native PipeANN'],['#0072B2','#D55E00'],[200,400]):
        x=[int(r[key]) for r in rows];y=[float(r['recall_at_10']) for r in rows]
        assert next(xx for xx,yy in zip(x,y) if yy>=.92)==selected
        ax.plot(x,y,color=color,lw=1.2,zorder=2)
        for xx,yy in zip(x,y):
            ax.scatter(xx,yy,s=30,facecolor=color if yy>=.92 else 'white',edgecolor=color,zorder=3)
        selected_y=y[x.index(selected)]
        ax.scatter(selected,selected_y,s=100,facecolor='none',edgecolor='black',linewidth=.9,zorder=4)
        ax.annotate(f'L = {selected}\nRecall = {selected_y:.5f}',xy=(selected,selected_y),
                    xytext=(.43,.33),textcoords='axes fraction',fontsize=8,
                    arrowprops={'arrowstyle':'-','lw':.7},ha='left')
        ax.axhline(.92,color='.35',ls='--',lw=.8)
        ax.text(54,.925,'Target 0.92',fontsize=8,color='.3')
        ax.set_xscale('log',base=2);ax.set_xticks(x,[str(xx) for xx in x]);ax.set_xlim(40,1950)
        ax.set_ylim(.68,1.015);ax.set_yticks([.7,.8,.9,1]);ax.set_xlabel('Search parameter L')
        ax.set_title(title);ax.grid(axis='y',color='.91',lw=.6)
    axes[0].set_ylabel('Calibration Recall@10')
    fig.text(.5,.06,'2,000 calibration queries per point; circled point is the selected quality setting.',ha='center',fontsize=8)
    fig.text(.5,.01,'Each kernel retains its own search semantics; equal L does not imply equal work.',ha='center',fontsize=8)
    save(fig,'vamana-pipeann-calibration')
    # Encode unmeasured cells explicitly, never as zero recall or inferred values.
    rs=[100,200,400,800,1600];efs=[128,256,512,1024,2048]
    lookup={(int(r['r']),int(r['ef_search'])):float(r['recall_at_10']) for r in h}
    fig,ax=plt.subplots(figsize=(5.4,3.25))
    fig.subplots_adjust(left=.18,right=.98,top=.86,bottom=.27)
    for row,r in enumerate(rs):
        for col,ef in enumerate(efs):
            value=lookup.get((r,ef))
            color='#D8EEDC' if value is not None and value>=.92 else '#E6EBF1' if value is not None else 'white'
            ax.add_patch(Rectangle((col-.5,row-.5),1,1,facecolor=color,edgecolor='.7',lw=.6))
            ax.text(col,row,'--' if value is None else f'{value:.5f}',ha='center',va='center',fontsize=9,color='.15')
    ax.set_xlim(-.5,4.5);ax.set_ylim(4.5,-.5)
    ax.set_xticks(range(5),[str(x) for x in efs]);ax.set_yticks(range(5),[str(x) for x in rs])
    ax.set_xlabel('efSearch');ax.set_ylabel('Rerank candidates r');ax.set_title('HNSW-PQ: calibration quality')
    for spine in ax.spines.values():spine.set_visible(False)
    ax.tick_params(length=0)
    fig.legend(handles=[Patch(facecolor='#D8EEDC',label=r'Recall $\geq$ 0.92'),
                        Patch(facecolor='#E6EBF1',label='Recall < 0.92'),
                        Patch(facecolor='white',edgecolor='.7',label='Not tested')],
               loc='lower center',bbox_to_anchor=(.5,.065),ncol=3,frameon=False)
    fig.text(.5,.018,'11 measured settings; six feasible; no serving configuration selected.',ha='center',fontsize=8)
    save(fig,'hnswpq-calibration')
    campaign=json.loads((ROOT/'provenance/campaign.json').read_text())
    nsg=campaign['tasks']['F3a']
    vselected=next(r for r in v if r['selected']=='True')
    pselected=next(r for r in p if r['selected']=='True')
    operating=[dict(kernel='CXL-ANNS-IND-SW / NSG',setting='L='+str(nsg['calibration_L']),
                    calibration_recall=nsg['calibration_recall_at_10'],
                    test_recall=nsg['heldout_reference_recall_at_10'],status='20 mechanism timing runs accepted'),
               dict(kernel='Vamana/PQ',setting='L='+vselected['L'],calibration_recall=float(vselected['recall_at_10']),
                    test_recall='',status='Offline quality only'),
               dict(kernel='Native PipeANN',setting='L='+pselected['l_search'],calibration_recall=float(pselected['recall_at_10']),
                    test_recall='',status='Offline quality only'),
               dict(kernel='HNSW-PQ',setting='Six feasible settings; no serving selection',calibration_recall='',
                    test_recall='',status='Offline quality only; retain resource-accounting limitation')]
    write_csv('quality-operating-points.csv',operating)
    return {'Vamana/PQ':len(v),'Native PipeANN':len(p),'HNSW-PQ':len(h)}


def main():
    manifest=json.loads((ROOT/'provenance/source-files.json').read_text())
    for item in manifest['files']:
        assert sha(ROOT/item['bundle'])==item['sha256'],item['bundle']
    summaries=cxl_mechanisms();points=calibrations()
    for path in ROOT.glob('figures/*.pdf'):
        assert path.stat().st_size>1000
    report={'data_integrity_passed':True,'cxl_runs':20,'cxl_repeats_per_mode':5,
        'calibration_points':points,'cxl_summaries':summaries,
        'display':'All CXL paired repetitions and medians; no confidence intervals for these figures.',
        'calibration_display':'All measured points; no interpolation, timing metric, or invented repetition.',
        'render_script_sha256':sha(Path(__file__)),
        'outputs':[{'path':str(p.relative_to(ROOT)),'sha256':sha(p),'bytes':p.stat().st_size} for p in OUTPUTS]}
    (ROOT/'provenance/render.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps({'data_integrity_passed':True,'cxl_runs':20,'calibration_points':points,
                      'figures':3,'table_csvs':2}))


if __name__=='__main__':
    main()
