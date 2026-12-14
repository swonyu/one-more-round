"""Retarget a selection of CMU recordings to the Tideway cast. Units are metres.

Usage: python BakeMotion.py <folder with selected .amc and .asf files> <Motion.bin>
Recordings are sampled at 120 Hz with world translation separated from joint motion.
The data used in this project was obtained from mocap.cs.cmu.edu.
The database was created with funding from NSF EIA-0196217.
"""
from Acclaim import read, unit, norm, turn
from pathlib import Path
import numpy as np
from scipy.ndimage import gaussian_filter1d
from scipy.spatial.transform import Rotation
from functools import lru_cache
import struct, sys, zlib

L, R = 0, 1
X,Y,Z=np.eye(3)
# clip, source, first, contact, last, gameplay contact, mix, pivot side
takes=[
 (1,'07_02',70,70,201,0.,.99,L),
 (2,'09_01',34,78,122,0.,.99,L),
 (3,'144_26',262,300,327,.66,.47,R),
 (4,'144_13',207,233,263,.40,.91,L),
 (5,'144_20',292,321,353,.45,.945,R),
 (6,'144_13',1550,1582,1619,.50,.745,L),
 (7,'135_07',52,115,175,.53,.96,R),
 (8,'135_09',393,469,537,.58,.92,R),
]
def stack(a):return np.stack(a,axis=1)
def project(a):return a*[1,1,0]
def dot(a,b):return np.sum(a*b,axis=-1,keepdims=True)
def ease(a):
    a=np.clip(a,0,1)
    return a*a*(3-2*a)
def lerp(a,b,t):return a+(b-a)*t
def fix_chain(base,middle,tip,upper,lower,guide):
    vector=tip-base
    axis=unit(vector)
    reach=np.clip(norm(vector)[:,None],abs(upper-lower)+.0005,upper+lower-.00025)
    along=(upper*upper-lower*lower+reach*reach)*.5/reach
    pole=middle-base
    side=pole-axis*dot(pole,axis)
    bias=guide-axis*dot(guide,axis)
    w=ease((.12-norm(side)[:,None])/.12)
    curve=unit(side+(w*.087+.014)*unit(bias))
    if upper==.449 and guide[1]>.93:
        # The knee bends toward the forefoot. If a dense capture crosses
        # a straight leg, use the flexion plane from the stable support foot.
        curve=unit(unit(bias)*.82+side*.72)
    return base+axis*along+curve*np.sqrt(np.maximum(0,upper*upper-along*along)),base+axis*reach
@lru_cache(maxsize=2)
def load(path,clip):
    return read(path,clip)
def bake(path,idx,clip,start,hit,end,impact,weight,pivot):
    p,m=load(path,clip)
    ids=np.arange(start,end+1)
    walk=idx<=2
    punch=4<=idx<=6 or idx==8
    strike=idx>=4
    kick=idx==7
    if walk:
        heading=unit(project(p['root'][end]-p['root'][start]))
    else:
        front=p[('l','r')[pivot]+('tibia' if kick else 'hand')][hit]-p['root'][hit]
        heading=unit(project(front)) if strike else Y
    basis=np.stack([np.cross(heading,Z), heading, Z])
    def pt(name):return turn(basis,p[name][ids]-p['root'][ids])
    def axis(name,i):return turn(basis,m[name][ids,:,i])
    def between(a,b):return unit(pt(b)-pt(a))
    t=(ids-start)[:,None]/(end-start)
    phase=(hit-start)/float(end-start)
    drive=ease((t-.05)/max(.001,phase-.05))*ease((.94-t)/max(.001,.94-phase)) if strike else np.zeros_like(t)
    hipaxis=between('lhipjoint','rhipjoint')
    chestaxis=between('lclavicle','rclavicle')
    spine=unit((pt('lclavicle')+pt('rclavicle'))*.5-(pt('lhipjoint')+pt('rhipjoint'))*.5)
    if not walk:
        hipaxis=unit(lerp(np.tile(unit(X-Y*.36),(len(ids),1)),hipaxis,.44 if punch else .92))
    hip=turn(basis,p['root'][ids])
    drift=project(hip-lerp(hip[0],hip[-1],t))
    hip=drift*(.94 if walk else .07)
    hip+=drive*[0,(0,0,0,0,.105,.242,.158,.45,.302)[idx],0]
    if kick:hip+=drive*[-.035,0,0]
    shape=hipaxis*.097
    hips=[hip-shape,hip+shape]
    legs=[];lower=[]
    for j,q in enumerate(('l','r')):
        knee=hips[j]+between(q+'hipjoint',q+'femur')*.449
        ankle=knee+between(q+'femur',q+'tibia')*.445
        # Rebuild shoe orientation from the original ball marker. Avoid amplifying noise
        # at floor contact. The actor mesh puts the toe marker 39 mm below a level ankle.
        ts=between(q+'tibia',q+'foot')
        base=unit(project(ts))
        if walk:
            # The ball marker can sit almost directly below the ankle at toe-off.
            # Use heel-to-toe direction with a forward limit through that arc.
            vec=project(pt(q+'toes')-pt(q+'tibia'))
            base=unit(Y+X*np.clip(vec[:,0:1]/np.maximum(.087,vec[:,1:2]),-.38,.38))
        pitch=np.arctan2(ts[:,2:3],norm(project(ts))[:,None])+.39
        pitch=np.clip(pitch,-1.15,1.26)
        height=p[q+'foot'][ids,2:3]
        if walk:pitch=np.clip(pitch,-.86,.48)
        if not kick:pitch*=.13+.87*ease((height-.038)/.08)
        shoe=base*(.147*np.cos(pitch)+.039*np.sin(pitch))
        shoe+=Z*(.147*np.sin(pitch)-.039*np.cos(pitch))
        bottom=np.minimum(ankle[:,2:3]-.082*np.cos(pitch)-.061*np.sin(pitch),
                          ankle[:,2:3]+shoe[:,2:3]-.041+.021*np.sin(pitch))
        lower.append(bottom)
        legs.append([knee,ankle,shoe])
    floor=np.minimum(*lower)
    if idx==2:
        # Retain the flight interval of the recorded run.
        gap=np.clip(np.minimum(*[p[q+'foot'][ids,2:3] for q in ('l','r')])-.028,0,.16)
        floor-=gap*.86
    if punch or idx==3:
        floor=lerp(floor,-.854+drive*.026,.81)
    lift=-Z*floor
    hip+=lift
    for j in range(2):
        hips[j]+=lift
        knee,ankle,shoe=legs[j]
        knee+=lift;ankle+=lift
        if not walk:
            s=2*j-1
            planted=np.array([s*.176,-s*.243,.082])
            if kick:
                if j==L:
                    planted=planted+[0,.064,0]
                    ankle=lerp(ankle,planted,.86)
            else:
                ankle=lerp(ankle,planted,.87)
                shoe=lerp(shoe,unit(Y+X*(s*.135))*.147-Z*.039,.7)
            ankle[:,2]=np.maximum(ankle[:,2],.082)
            knee,ankle=fix_chain(hips[j],knee,ankle,.449,.445,Y*(.72 if kick else 1)+X*s*.23)
        legs[j]=[knee,ankle,ankle+shoe]
    neck=hip+spine*.52
    chest=hip+spine*.342
    # Reorient the eyes forward while retaining recoil, tilt and small gaze changes.
    look=unit(lerp(axis('head',1),Y,.19 if walk else .775))
    upright=unit(lerp(axis('head',2),Z,.21 if walk else .69))
    upright=unit(upright-look*dot(upright,look))
    center=neck+unit(spine*.53+upright*.47)*.177+look*.017
    eyes=center+look*.088
    top=center+upright*.120
    shoulder=hip+spine*.491
    arms=[]
    for j,q in enumerate(('l','r')):
        s=2*j-1
        root=shoulder+chestaxis*.208*s
        elbow=root+between(q+'clavicle',q+'humerus')*.307
        wrist=elbow+between(q+'humerus',q+'radius')*.274
        direction=unit(lerp(between(q+'radius',q+'hand'),unit(wrist-elbow),.68 if not walk else .33))
        if not walk:
            guard=eyes+np.array([s*.142,.141 if j==L else .086,-.158])
            if j!=pivot or kick or idx==3:
                amt=.55 if kick else .83 if idx==3 else .72
                wrist=lerp(wrist,guard,amt)
                direction=unit(lerp(direction,unit(Z+Y*.32-X*.24*s),amt))
            else:
                # Keep the release height consistent across performers. The hook turns
                # inward around a lifted elbow instead of passing through the other hand.
                wrist=lerp(guard,wrist,.54+.46*drive)
                if idx==6:
                    arc=np.sin((t-phase)*np.pi)*.355
                    target=np.hstack([arc,hip[:,1:2]+.58+0*arc,hip[:,2:3]+.63])
                    wrist=lerp(wrist,target,drive*.89)
                    elbow=lerp(elbow,root+np.array([-.115,.28,.038]),drive*.9)
                    direction=unit(lerp(direction,unit(X+Y*.83),drive*.92))
                else:
                    wrist[:,0:1]*=1-.83*drive
                    wrist[:,2:3]=lerp(wrist[:,2:3],hip[:,2:3]+(.556 if idx==8 else .657),drive*.57)
                    direction=unit(lerp(direction,Y,drive*.61))
            elbow,wrist=fix_chain(root,elbow,wrist,.307,.274,-Z+X*s*.38)
        arms.append([root,elbow,wrist,wrist+direction*.097])
    joints=[hip,chest,neck,eyes,eyes+look*.151,top]+hips
    joints+=list(x for pair in zip(*legs) for x in pair)
    joints+=list(x for pair in zip(*arms) for x in pair)
    sample=stack(joints)
    assert sample.shape==(len(ids),22,3)
    if walk:
        # Preserve foot direction while closing the hip and ankle loops.
        offset=sample[-1]-sample[0]
        offset[12:14]=offset[10:12]
        sample-=ease(t[:,None])*offset
        if idx==2:
            sample=np.roll(sample[:-1],start-hit,axis=0)
            sample=np.concatenate([sample,sample[:1]])
    sample=gaussian_filter1d(sample,.71,axis=0,mode='nearest')
    # Loop closure and filtering can shorten individual segments. Restore
    # joint lengths along the smoothed orientations, moving each chain in order.
    filtered=sample.copy()
    for j in (0,1):
        for a,b,d in [(6,8,.449),(8,10,.445),(10,12,np.hypot(.147,.039)),(14,16,.307),(16,18,.274),(18,20,.097)]:
            sample[:,b+j]=sample[:,a+j]+unit(filtered[:,b+j]-filtered[:,a+j])*d
    base_height=sample[:,10:12,2].min(1)
    sample[:,:,2]+=np.maximum(0,.079-base_height)[:,None]
    if walk: sample[-1]=sample[0]
    if strike:
        pos=sample[hit-start,(13 if kick else 20+pivot)]
        print(clip,idx,'contact',np.round(pos,3),'support',np.round(sample[hit-start,10:12,2],3))
    else:print(clip,idx,'pelvis',np.round([sample[:,0,2].min(),sample[:,0,2].max()],3))
    assert np.isfinite(sample).all() and abs(sample).max()<2.5
    raw=np.rint(sample*1000).astype('<i2').tobytes()
    return struct.pack('<HHfff',idx,len(sample),phase,impact,weight)+raw
def main():
    path,out=sys.argv[1:]
    data=b''.join(bake(path,*take) for take in takes)
    header=struct.pack('<4sIII',b'OMC1',len(takes),len(data),zlib.crc32(data))
    Path(out).write_bytes(header+data)
if __name__=='__main__':main()
