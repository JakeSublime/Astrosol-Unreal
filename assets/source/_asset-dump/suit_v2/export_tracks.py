"""Dump local bone tracks in Unreal space so update_anims.py can rewrite the existing clips in place."""
import os, sys, json, pickle
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
import suit_common as C
from rig import *
from export_anim import C2U
from clips import footsteps


def local_ue(G):
    W = {n: (C2U @ G[n][0] @ C2U @ UER[n], C2U @ G[n][1] * 100) for n in NAMES}; out = {}
    for n in NAMES:
        R_, t = W[n]; p = PAR[n]
        if p: PR, pt = W[p]; t = PR.T @ (t - pt); R_ = PR.T @ R_
        out[n] = (R_, t)
    return out


CL = pickle.load(open(os.path.join(C.WORK, 'clips.pkl'), 'rb'))
out = {}
for name, (fr, loop) in CL.items():
    L = [local_ue(G) for G in fr]; tr = {}
    for n in NAMES:
        q = np.array([m2q(l[n][0]) for l in L]); t = np.array([l[n][1] for l in L])
        for i in range(1, len(q)):
            if q[i] @ q[i - 1] < 0: q[i] = -q[i]
        if np.abs(q - q[0]).max() < 1e-6: q = q[:1]
        if np.abs(t - t[0]).max() < 1e-4: t = t[:1]
        tr[n] = [t.round(4).tolist(), q.round(7).tolist()]
    k = len(fr) // 3
    out[name] = {'frames': len(fr), 'loop': bool(loop), 'steps': footsteps(name), 'tracks': tr, 'k': k,
                 'check': {b: (C2U @ fr[k][b][1] * 100).round(3).tolist() for b in ('camera', 'hand_l', 'hand_r', 'head', 'foot_l')}}
json.dump(out, open(os.path.join(C.WORK, 'tracks.json'), 'w'))
# Keep the fitted right-hand sockets in step with the clips.
for k in ('ToolSocket_R', 'HandSocket_R'):
    b, p, f, u = SOCK[k]
    SOCKJ[k] = {'bone': b, 'pos': (C2U @ p * 100).tolist(), 'fwd': (C2U @ f).tolist(), 'up': (C2U @ u).tolist()}
json.dump(SOCKJ, open(os.path.join(C.EXTRA, 'suit_v2_sockets.json'), 'w'), indent=1)
print('TRACKS', len(out))
