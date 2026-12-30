import os, sys, pickle, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from rig import *
CL = pickle.load(open(os.path.join(C.WORK, 'clips.pkl'), 'rb'))
B = ['camera', 'hand_l', 'hand_r', 'lowerarm_l', 'lowerarm_r', 'foot_l', 'foot_r', 'calf_l', 'calf_r', 'pelvis']
def d(a, b, bs=B): return max(np.linalg.norm(a[k][1] - b[k][1]) for k in bs) * 100
def ang(a, b): return math.degrees(math.acos(np.clip((np.trace(a.T @ b) - 1) / 2, -1, 1)))
base = CL['idle'][0][0]
for n, (fr, lp) in CL.items():
    steps = [(d(fr[i], fr[i + 1]), i) for i in range(len(fr) - 1)]
    worst = max((ang(fr[i][k][0], fr[i + 1][k][0]), i, k) for i in range(len(fr) - 1) for k in B + ['upperarm_l', 'upperarm_r', 'thigh_l', 'thigh_r'])
    pit = min(math.degrees(math.asin(np.clip((g['camera'][0] @ [0, 1, 0])[2], -1, 1))) for g in fr)
    print('CHK %-20s start %.2f end %.2f maxstep %.1f@%d rot %.0f@%d %s pitch %.0f' % (n, d(fr[0], base), d(fr[-1], base), *max(steps), *worst, pit))
def link(a, b): print('LNK %s -> %s %.3f' % (a, b, d(CL[a][0][-1], CL[b][0][0])))
for g in ('forward', 'back', 'left', 'right'):
    link('jog_%s_start' % g, 'jog_' + g); link('jog_' + g, 'jog_%s_stop' % g)
for a, b in (('jog_forward', 'jog_forward_to_back'), ('jog_forward_to_back', 'jog_back'), ('jog_back', 'jog_back_to_forward'), ('jog_back_to_forward', 'jog_forward'),
             ('jump', 'float'), ('float', 'land'), ('wrist_raise', 'wrist_hold'), ('wrist_hold', 'wrist_lower')): link(a, b)
