# Writes a cube with rounded edges (96 units wide, to sit in a 100-unit cell) as an OBJ file.
import sys, itertools
h, r, n = 48.0, 9.0, 5
t = [-h + r*i/n for i in range(n)] + [-h+r, 0, h-r] + [h - r + r*i/n for i in range(1, n+1)]
m = len(t); v, vt, vn, f = [], [], [], []
for ax, s in itertools.product(range(3), (-1, 1)):
    base = len(v)
    for a in t:
        for b in t:
            q = [0]*3; q[ax] = s*h; q[(ax+1)%3] = a; q[(ax+2)%3] = b
            i = [max(-(h-r), min(h-r, c)) for c in q]; d = [x-y for x, y in zip(q, i)]
            l = sum(x*x for x in d)**.5; d = [x/l for x in d]
            v.append([x+r*y for x, y in zip(i, d)]); vn.append(d); vt.append((a/(2*h)+.5, b/(2*h)+.5))
    for i in range(m-1):
        for j in range(m-1):
            a, b, c, d = (base+x+1 for x in (i*m+j, (i+1)*m+j, (i+1)*m+j+1, i*m+j+1))
            f.append((a, b, c, d) if s > 0 else (d, c, b, a))
with open(sys.argv[1], 'w') as o:
    for x in v: o.write('v %.4f %.4f %.4f\n' % tuple(x))
    for x in vt: o.write('vt %.4f %.4f\n' % x)
    for x in vn: o.write('vn %.4f %.4f %.4f\n' % tuple(x))
    for a, b, c, d in f: o.write('f %d/%d/%d %d/%d/%d %d/%d/%d\nf %d/%d/%d %d/%d/%d %d/%d/%d\n' % tuple(x for k in (a, b, c, a, c, d) for x in (k, k, k)))
