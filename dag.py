n = 10_000_000
L = ["graph TD"]
def d(i): return i.bit_length() - 1
for i in range(1, 16):
    L.append(f'S{i}["split<br>w=c"]')
    L.append(f'M{i}["merge {n >> d(i):,}<br>w={n >> d(i):,}"]')
for i in range(16, 32):
    L.append(f'L{i}["sort 625,000<br>w≈1.2e7"]')
for i in range(1, 16):
    for c in (2*i, 2*i+1):
        L.append(f"S{i} --> " + (f"S{c}" if c < 16 else f"L{c}"))
for i in range(16, 32):
    L.append(f"L{i} --> M{i//2}")
for i in range(2, 16):
    L.append(f"M{i} --> M{i//2}")
L.append("classDef crit fill:#f99,stroke:#c00")
L.append("class S1,S2,S4,S8,L16,M8,M4,M2,M1 crit")
print("\n".join(L))
