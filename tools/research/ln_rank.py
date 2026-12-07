import json,sys
d=json.load(open(sys.argv[1]))
b=d['base']['lowest_hq']; bg=d['base']['guitarset']
def ok(m):
    return dict(
     unw=m['dy_E2B2_unw_db']<=-30, pres=m['dy_E2B2_pres_db']>=-3, e3=m['dy_E2E3_unw_db']<=-20, onset=m['onset_ms']<=20,
     am=m['am_pct']<=b['am_pct']*1.12+0.2 and m['chord_am_pct']<=b['chord_am_pct']*1.12,
     stag=m['stag_on_ms']<=b['stag_on_ms']*1.1, chg=m['chg_new_ms']<=b['chg_new_ms']*1.1 and m['chg_old_ms']<=b['chg_old_ms']*1.1)
rows=[]
for n,m in d.items():
    mm=m['lowest_hq']; g=m['guitarset']; o=ok(mm)
    rows.append((sum(o.values()),n,mm,g,o))
rows.sort(key=lambda r:(-r[0],-r[3]['isolated_pct']))
print("base: onset %.1f stag %.1f chg %.1f/%.1f am %.1f/%.1f level %.1f  GS correct %.1f iso %.1f"%(b['onset_ms'],b['stag_on_ms'],b['chg_new_ms'],b['chg_old_ms'],b['am_pct'],b['chord_am_pct'],b['level_db'],bg['correct_pct'],bg['isolated_pct']))
print("%-18s%3s %5s %5s %5s %5s %6s %5s %5s %5s %5s %7s %6s %6s"%("set","ok","E2B2u","E2B2p","E2E3u","onset","stag","chg","level","chAM","GScor","GSiso","GSlost","dWp10"))
for k,n,m,g,o in rows[:22]:
    fails=[x for x,v in o.items() if not v]
    print("%-18s%3d %5.0f %5.1f %5.0f %5.1f %6.1f %5.0f %5.1f %5.1f %5.1f %7.1f %6.1f %6.1f %s"%(n,k,m['dy_E2B2_unw_db'],m['dy_E2B2_pres_db'],m['dy_E2E3_unw_db'],m['onset_ms'],m['stag_on_ms'],m['chg_new_ms'],m['level_db'],m['chord_am_pct'],g['correct_pct'],g['isolated_pct'],g['lost_pct'],g['dWanted_p10_db'],",".join(fails)))
