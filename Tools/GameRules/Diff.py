"""Compare predictions with real probe traces. Never use expected IDs as input."""
from pathlib import Path
from collections import Counter
import argparse, csv, subprocess
from itertools import zip_longest

def run(folder,mode,*args):
    p=subprocess.run([exe,mode,*args],cwd=folder,check=True,stdout=subprocess.PIPE)
    return p.stdout.decode('latin1').splitlines()

def compare(label,field,a,b):
    stats[field]+=len(b)
    changed=[(i,x,y) for i,(x,y) in enumerate(zip_longest(a,b)) if x!=y]
    if changed:
        i,x,y=changed[0]
        errors.append([label,field,len(changed),i,x,y])
        gaps[field]+=len(changed)

def inspect(d,m,trace,plus):
    label=f'{trace.stem}/{d.parent.name if d.name=="0" else d.name}/{m}'
    real=trace.read_bytes().decode('latin1').splitlines()
    got=run(d,m,'inspect',str(plus),*(['map'] if trace.name=='read.tsv' else []))
    for prefix in ['file','load','section','raw','enum','query'] + (['id'] if trace.name=='probe.tsv' else []):
        def selected(lines):
            return ['load\t1' if l=='load\t2' else l for l in lines if l.startswith(prefix+'\t')]
        compare(label,prefix,selected(got),selected(real))
    return int(got[-1].split('\t')[1])

def matrix():
    # The frame-150 batch creates a fresh INI per map, but the Ares counter is process-wide.
    for m in 'VAP':
        path=sorted((decomp/'build/maptest2').glob('run-*/02_indirect/'+m+'/batch.txt'))[-1]
        plus=0
        for name in path.read_text().splitlines():
            d=path.parent/name
            plus=inspect(d,m,d/'read.tsv',plus)
    for directory in ('ini-matrix/run-20270101-235657-785','ini-paired/run-20270102-000234-763',
                      'ini-paired/run-20270102-000402-258'):
        for p in (decomp/'build'/directory).glob('*/0/probe.tsv'):
            inspect(p.parent,'A',p,0)
    with (game/'INI-Cross/summary.tsv').open(encoding='utf-8') as stream:
        for r in csv.DictReader(stream,delimiter='\t'):
            if r['mode']=='0':
                inspect(game/'INI-Cross'/r['case'],'A',Path(r['trace']),0)

def parse(lines):
    stages={}
    for line in lines:
        r=line.split('\t')
        if r[0]=='stage':
            tables={}
            stages.setdefault(r[1],[]).append(tables)
        elif r[0]=='table':
            ids=[]
            tables[r[1]]=ids
        elif r[0]=='id':
            assert int(r[1])==len(ids)
            ids.append(r[2])
    return stages

def data(path):
    return parse(path.read_bytes().decode('latin1').splitlines())

def check_tables(label, folder, mode, inputs, trace, rules=False):
    predicted=parse(run(folder,mode,'tables',*inputs))
    trigger=parse(run(folder,mode,'trigger',*inputs))
    observed=data(trace)
    # OverlayTypes has no implicit AI registrations. Check the actual editor source
    # selection separately from a full game replay with a multiplayer mode.
    source=parse(run(folder,mode,'source',*inputs[:2],*(['rules'] if rules else ['rules+map',inputs[3]])))
    gold=observed['RulesOnly' if rules else 'AfterMap'][-1]
    calculated=source['AfterInitialize' if rules else 'ScenarioEnd'][-1]
    compare(label,'source.OverlayTypes',calculated['OverlayTypes'],gold['OverlayTypes'])
    if rules:
        pairs=[('AfterInitialize','RulesOnly')]
    else:
        pairs=[(s,s) for s in ('AfterInitialize','AfterMap','ScenarioEnd')]
        if 'Playing150' in observed:pairs.append(('ScenarioEnd','Playing150'))
    for left,right in pairs:
        expected=observed[right][-1]
        assert len(expected)==18
        if left in trigger:
            for k,ids in expected.items():
                compare(label+'/'+right,'trigger.'+k,trigger[left][-1][k],ids)
        for k,ids in expected.items():
            compare(label+'/'+right,k,predicted[left][-1][k],ids)
    if not rules:
        # Stock startup reads the menu animation list before Initialize clears all types.
        if len(observed['AfterAnimList'])==4 and not observed['BeforeAnimList'][1]['Animations']:
            observed['AfterAnimList'].pop(0)
        for stage in ('AfterAnimList','AfterObjects'):
            assert len(predicted[stage])==len(observed[stage]),label
            for i,(a,b) in enumerate(zip(predicted[stage],observed[stage])):
                for k in ('Animations','WeaponTypes'):
                    compare(f'{label}/{stage}/{i}',k,a[k],b[k])

def check_parameters(stock, inputs):
    # Also check shipped mod profiles so new StrictOrder entries cannot silently use the fallback.
    available=parse(run(stock,'V','trigger',*inputs))['AfterInitialize'][-1]
    for file in (exe.parents[2]/'Supplementary').rglob('FAData_TriggerAndScript.ini'):
        section=file.read_bytes().decode('latin1').split('[NewParamTypes]',1)[1].split('\n[',1)[0]
        names=[]
        for line in section.splitlines():
            key,sep,value=line.partition('=')
            if not sep or not key.strip().isdigit():continue
            fields=[x.strip() for x in value.split(';',1)[0].split(',')]
            if fields[1] in ('0','fadata') or fields[2]!='1' or fields[4:5]==['1']:continue
            if key.strip() in ('515','527','539') and fields[1] not in ('2','rules+map'):
                raise ValueError(f'{file}: {key} must include map additions')
            names.append(fields[0])
        if not names: raise ValueError(f'No StrictOrder parameters in {file}')
        compare(str(file),'strictOrder.sections',[x if x in available else None for x in names],names)

def registries():
    import tempfile,shutil
    stock=exe.parent/'stock'
    files=['rulesmd.ini','artmd.ini','mpbattlemd.ini','probe.ini','aimd.ini']
    check_parameters(stock,files[:2])
    trace=decomp/'build/vanilla/run-20270102-003402-969/probe.tsv'
    check_tables('stock',stock,'V',files[:2],trace,True)
    with (decomp/'build/maptest2/scenes.tsv').open(encoding='utf-8') as f:
        scenes=list(csv.DictReader(f,delimiter='\t'))
        assert Counter(x['mode'] for x in scenes)==Counter(V=15,A=15,P=15)
        assert len({(x['case'],x['mode']) for x in scenes})==45
        for scene in scenes:
            m=scene['mode']
            path=decomp/scene['path']
            with tempfile.TemporaryDirectory(dir=exe.parent) as tmp:
                for name in files:
                    if name!='probe.ini':shutil.copyfile(stock/name,Path(tmp)/name)
                for p in (decomp/'build/maptest2/cases'/scene['case']).glob('*.ini'):
                    shutil.copyfile(p,Path(tmp)/p.name)
                check_tables(scene['case']+'/'+m,Path(tmp),m,files,path/'probe.tsv')
    # Rebuild the previously tested variant by appending the original fixture.
    blue=game.parent/'Bluehaze_dev'
    bluefiles=['rulesmd.ini','artmd.ini','mpmeatmd.ini','spawnmap.ini','aimd.ini']
    results=decomp/'build/yr-registry-results'
    check_tables('base',blue,'A',bluefiles,results/'base.tsv')
    with tempfile.TemporaryDirectory(dir=exe.parent) as tmp:
        for p in blue.glob('*.ini'):shutil.copyfile(p,Path(tmp)/p.name)
        shutil.copytree(blue/'INI',Path(tmp)/'INI')
        with (Path(tmp)/'spawnmap.ini').open('ab') as f:
            f.write(b'\r\n[Animations]\r\n9=YRTESTFIRST\r\n1=SMOKEY2\r\n8=YRTESTSECOND\r\n[General]\r\nOreTwinkle=YRTESTIMPLICIT\r\n')
        import hashlib
        assert hashlib.sha256((Path(tmp)/'spawnmap.ini').read_bytes()).hexdigest()=='f3f53127805b02e797ee37fd5704ee53aa1581afa0fe5fb1566eea5c559d2f60'
        check_tables('variant',Path(tmp),'A',bluefiles,results/'variant.tsv')

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('decomp',type=Path)
    parser.add_argument('game',type=Path)
    parser.add_argument('--only',choices=['ini','tables'])
    args=parser.parse_args()
    decomp=args.decomp.resolve()
    game=args.game.resolve()
    exe=Path(__file__).resolve().parents[2]/'build/GameRules/Replay.exe'
    errors=[];stats=Counter();gaps=Counter()
    if args.only!='tables':matrix()
    if args.only!='ini':registries()
    output=exe.with_name((args.only or 'all')+'-diff.tsv')
    with output.open('w',newline='',encoding='utf-8') as stream:
        writer=csv.writer(stream,delimiter='\t')
        writer.writerow(['case','field','errors','firstIndex','prediction','game'])
        writer.writerows(errors)
    with exe.with_name((args.only or 'all')+'-summary.tsv').open('w',newline='',encoding='utf-8') as stream:
        writer=csv.writer(stream,delimiter='\t')
        writer.writerow(['field','observations','differences'])
        writer.writerows((k,n,gaps[k]) for k,n in sorted(stats.items()))
    if args.only!='tables' and stats['load']!=576:
        raise RuntimeError(f"Expected 576 recorded INI loads, found {stats['load']}")
    print('observations',stats,'differences',gaps)
    for row in errors[:10]:print(str(row)[:140])
    raise SystemExit(bool(errors))
