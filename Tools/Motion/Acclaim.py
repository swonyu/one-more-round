"""Read an explicitly selected Carnegie Mellon University ASF/AMC take at 120 Hz."""
import numpy as np
from scipy.spatial.transform import Rotation
from pathlib import Path
import re
from collections import defaultdict

def rotation(v):
    return Rotation.from_euler('xyz',np.asarray(v),degrees=True).as_matrix()
def norm(v):return np.linalg.norm(v,axis=-1)
def unit(v):return v/np.maximum(.000001,norm(v)[...,None])
def turn(matrix,vector):return np.einsum('...ij,...j->...i',matrix,vector)
def read(folder,clip):
    path=Path(folder)
    name=clip.split('_')[0]
    text=(path/(name+'.asf')).read_text()
    length=float(re.search(r'length\s+([0-9.]+)',text).group(1))
    skeleton,links=text.split(':bonedata')[1].split(':hierarchy')
    rest={};parent={};channels={};axes={}
    for block in re.findall(r'\bbegin\b(.*?)\bend\b',skeleton,flags=re.S):
        lines=[x.split() for x in block.splitlines() if x.strip()]
        q={x[0]:x[1:] for x in lines}
        bone=q['name'][0]
        rest[bone]=np.array(q['direction'],float)*float(q['length'][0])*.0254/length
        axes[bone]=rotation(np.array(q['axis'][:3],float))
        if q['axis'][3].upper()!='XYZ':raise ValueError('Unexpected ASF axis order')
        channels[bone]=['xyz'.index(a[1]) for a in q.get('dof',[])]
    for row in links.splitlines():
        p=row.split()
        if len(p)>1:
            for child in p[1:]:parent[child]=p[0]
    values=defaultdict(list)
    for line in (path/(clip+'.amc')).read_text().splitlines():
        if not line or line[0] in '#:':continue
        fields=line.split()
        if len(fields)<2:continue
        values[fields[0]].append(list(map(float,fields[1:])))
    # Ignore a truncated final sample only if all other samples are complete.
    counts=[len(values[b]) for b in ('root',*parent) if b=='root' or channels[b]]
    if not counts or max(counts)-min(counts)>1:
        raise ValueError('Missing motion channels')
    last=min(counts)
    root=np.array(values['root'][:last])
    n=len(root)
    mat={'root':rotation(root[:,3:])}
    pos={'root':root[:,:3]*(.0254/length)}
    for child,par in parent.items():
        angle=np.zeros((n,3))
        if channels[child]:
            angle[:,channels[child]]=np.asarray(values[child][:last])
        C=axes[child]
        mat[child]=mat[par]@C@rotation(angle)@C.T
        pos[child]=pos[par]+turn(mat[child],rest[child])
    # CMU is +Y up, +X subject left. Canonical is +Y front, +X subject right.
    change=np.array([[-1.,0,0],[0,0,1.],[0,1.,0]])
    positions={k:turn(change,v) for k,v in pos.items()}
    directions={k:change@v@change.T for k,v in mat.items()}
    return positions,directions
if __name__=='__main__':
    import sys
    from scipy.signal import find_peaks
    np.set_printoptions(precision=3,suppress=True)
    for sample in sys.argv[2:]:
        p,m=read(sys.argv[1],sample)
        print(sample,len(p['root']),'feet',np.min([p[k][:,2].min() for k in ('lfoot','rfoot')]),'height',np.max(p['head'][:,2]),'fwd',np.mean(m['root'][:,:,1],axis=0))
        for side in ['l','r']:
            bone=side+('tibia' if sample.endswith(('_05','_07')) else 'hand')
            distance=norm((p[bone]-p['root'])[:,:2])
            peaks=find_peaks(distance,distance=27,prominence=.11)[0]
            print(side,[(int(i),round(float(distance[i]),2),round(float(p[bone][i,2]),2))for i in peaks[:16]])
