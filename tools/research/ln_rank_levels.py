import json,sys,subprocess,re
d=json.load(open(sys.argv[1])); b=d['base']['lowest_hq']
out=[]
for n,m in d.items():
    if n=='base': continue
    mm=m['lowest_hq']; g=m['guitarset']
    r=subprocess.run(['python3','-I','tools/research/ln_levels.py','build/ln/render_'+n,'build/ln_render_base','--lo','40','--hi','76'],capture_output=True,text=True).stdout
    mean=float(re.search(r'cand-ref per note: mean (-?[\d.]+)  min (-?[\d.]+)  max (-?[\d.]+)',r).group(1))
    rip=re.search(r'cand E2\.\.A3 \(notes 40\.\.57\): mean (-?[\d.]+)  min (-?[\d.]+)  max (-?[\d.]+)  ripple\(p-p\) ([\d.]+)',r)
    e2=float(mm['level_db'])
    ok=[mm['dy_E2B2_unw_db']<=-30, mm['dy_E2B2_pres_db']>=-3, mm['dy_E2E3_unw_db']<=-20, mm['onset_ms']<=20, mm['chord_am_pct']<=b['chord_am_pct']*1.12, mm['stag_on_ms']<=b['stag_on_ms']*1.1, mm['chg_new_ms']<=b['chg_new_ms']*1.1]
    out.append((sum(ok),g['isolated_pct'],n,mm,g,mean,float(rip.group(4)),e2))
out.sort(key=lambda r:(-r[0],-r[1]))
print("%-22s %2s %5s %5s %5s %6s %5s %5s %6s %6s %7s %6s"%("set","ok","onset","stag","chg","E2lvl","Dmean","ripAA","GScor","GSiso","GSlost","dWp10"))
for k,iso,n,m,g,mean,rip,e2 in out[:20]:
    print("%-22s %2d %5.1f %5.1f %5.0f %6.1f %5.1f %5.1f %6.1f %6.1f %7.1f %6.1f"%(n,k,m['onset_ms'],m['stag_on_ms'],m['chg_new_ms'],e2,mean,rip,g['correct_pct'],g['isolated_pct'],g['lost_pct'],g['dWanted_p10_db']))
