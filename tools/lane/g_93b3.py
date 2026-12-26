VA=0x4093b3
FILE='src/xpp/4086c0_c.cpp'
def gen(R):
    rg=R(["registers->","registers->","host->registers->"])
    x=""
    dr=R(["	volatile s_registers *registers = host->registers;\n","	s_registers *registers = (s_registers *)host->registers;\n"])
    glob=R([0,0,1,2]) # status shared
    mt=R(["word","dword","long","word"]); it=R(["dword","long","byte","word","dword"])
    decl=[dr]
    if glob: decl.append("	s_port_status status;\n")
    chd=R([0,1]); 
    if chd: decl.append("	s_port_changes changes;\n")
    md=R([0,0,1]); idl=R([0,0,1])
    if md: decl.append(f"	{mt} mask;\n")
    if idl: decl.append(f"	{it} i;\n")
    k=R([0,1,2,3]); decl=decl[k%len(decl):]+decl[:k%len(decl)]
    x+=''.join(decl)
    x+="	KeInitializeTimerEx(&host->port_timer, (TIMER_TYPE)0);\n	KeInitializeDpc(&host->port_dpc, function_40eb06, host);\n"
    def rg2(): return R(["registers->","registers->","registers->","host->registers->"])
    ty="" if glob else "s_port_status "
    def upd(reg):
        f=R([0,0,1,2,3,4])
        if f==0: return "status.current = 0;",f"{reg} = status.value;"
        if f==1: return "status.value &= 0xffff0000;",f"{reg} = status.value;"
        if f==2: return "status.current = 0;",f"dword value = status.value;\n		{reg} = value;"
        if f==3: return "*(word *)&status = 0;",f"{reg} = status.value;"
        return "status.current &= 0;",f"{reg} = status.value;"
    r1=rg2()+"root_status"; a,b_=upd(rg2()+"root_status")
    blk=R([0,1,2])
    body=("" if glob else "		s_port_status status;\n")+f"		status.value = {r1};\n		{a}\n		{b_}\n"
    st="	{\n"+body+"	}\n"
    if blk==1: st="	do\n	{\n"+body+"	}\n	while (0);\n"
    if blk==2: st="	if (1)\n	{\n"+body+"	}\n"
    pc=R(["	host->port_count = 4;\n","	host->port_count = 4;\n","	host->port_count = sizeof(dword);\n"])
    ch=("" if chd else "	s_port_changes changes;\n")+R(["	memset(&changes, 0, sizeof(changes));\n","	memset(&changes, 0, sizeof(changes));\n","	memset(&changes, 0, 4);\n","	{ s_port_changes *p = &changes; memset(p, 0, sizeof(*p)); }\n"])
    m=(f"	mask = 1;\n" if md else f"	{mt} mask = 1;\n")
    ini=R([0,1,2])
    cmp_=R(["i < host->port_count","host->port_count > i","i != host->port_count"])
    ii=(f"	i = 0;\n" if idl else f"	{it} i = 0;\n")
    seq=[pc,st,ch,m]
    if ini==1: seq.append(ii)
    n=R([0,0,1,2])
    for _ in range(n):
        p=R(list(range(len(seq)))); q=R(list(range(len(seq)))); seq.insert(q,seq.pop(p))
    x+=''.join(seq)
    adv=R(["i++, mask <<= 1","mask <<= 1, i++","i++, mask *= 2","i++, mask += mask"])
    lp=R([0,0,1,2,3])
    fi=("i = 0" if idl else f"{it} i = 0") if ini!=1 else ""
    port=R([0,0,1,2])
    P={0:rg2()+"root_port[i]",1:"*port",2:"port[i]"}[port]
    if port: x+=R(["	volatile dword *port = registers->root_port;\n","	dword *port = (dword *)registers->root_port;\n"])
    if port==1: adv="port++, "+adv if R([0,1]) else adv+", port++"
    c,d=upd(P)
    tst=R(["status.value & 1","status.current & 1","status.value & 1"])
    ors=R(["			changes.connected |= mask;\n			changes.changed |= mask;\n","			changes.connected |= mask;\n			changes.changed |= mask;\n","			changes.changed |= mask;\n			changes.connected |= mask;\n"])
    body=("" if glob==1 else "		s_port_status status;\n")+f"		status.value = {P};\n		if ({tst})\n		{{\n{ors}		}}\n		{c}\n		{d}\n"
    advs=''.join("		"+q.strip()+";\n" for q in adv.split(","))
    if lp in(0,): x+=f"	for ({fi}; {cmp_}; {adv})\n	{{\n{body}	}}\n"
    elif lp==1: x+=(f"	{fi};\n" if fi else "")+f"	while ({cmp_})\n	{{\n{body}{advs}	}}\n"
    elif lp==2: x+=(f"	{fi};\n" if fi else "")+f"	if ({cmp_})\n	do\n	{{\n{body}{advs}	}}\n	while ({cmp_});\n"
    else: x+=f"	for ({fi}; {cmp_}; )\n	{{\n{body}{advs}	}}\n"
    x+=f"	{rg2()}interrupt_enable = 0x40;\n	KIRQL irql = KeRaiseIrqlToDpcLevel();\n	function_40ea0d(host, &changes);\n	KfLowerIrql(irql);\n}}\n"
    return x
