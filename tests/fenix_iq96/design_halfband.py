import numpy as np, sys
fs=96000.0
def design(N,beta):
    M=(N-1)//2; n=np.arange(-M,M+1)
    h=0.5*np.sinc(n/2.0)*np.kaiser(N,beta)
    h[M]=0.5
    for k in range(N):
        if (k-M)%2==0 and k!=M: h[k]=0.0
    return h
def resp(h,f):
    n=np.arange(len(h))
    return np.abs(np.exp(-2j*np.pi*np.outer(f,n)/fs)@h)
best=None
for N in range(35,80,4):   # N=4k+3
    for beta in np.arange(5,10,0.1):
        h=design(N,beta)
        h=h/ (h.sum())   # DC gain 1
        fp=np.linspace(0,20000,400); fsb=np.linspace(28000,48000,800)
        rp=resp(h,fp); rs=resp(h,fsb)
        ripple=20*np.log10(rp.max()/rp.min()); att=-20*np.log10(rs.max())
        if att>=75 and ripple<0.1:
            if best is None or N<best[0]: best=(N,beta,att,ripple,h)
            break
    if best: break
N,beta,att,ripple,h=best
print("N",N,"beta",round(beta,2),"att",round(att,1),"ripple",round(ripple,4),file=sys.stderr)
M=(N-1)//2
odd=[h[M+k] for k in range(1,M+1,2)]
print("/* Kaiser halfband, N=%d, beta=%.2f: passband 0..20 kHz ripple %.3f dB, stopband 28..48 kHz >= %.1f dB (fs 96 kHz) */"%(N,beta,ripple,att))
print("#define HB_NPAIRS %d"%len(odd))
print("static const float32_t hb_pairs[HB_NPAIRS] = {")
print(",\n".join("    %.10ef"%c for c in odd))
print("};")
print("#define HB_CENTER (%.10ef)"%h[M])
