VA=0x40bc9e
FILE='src/xpp/40af96.cpp'
def gen(R):
    d=["	IRP *irp = unit->irp;\n","	dword state = unit->flags & STATE;\n","	dword offset;\n"]
    st=R(["	s_io_stack *stack = STACK(irp);\n","	s_io_stack *stack = STACK(unit->irp);\n"])
    if "(irp)" in st: k=R([1,1,2,3]); d.insert(k,st)
    else: d.insert(R([0,1,2,3]),st)
    top=R([0,0,0,1])
    x=''.join(d)+("	s_transfer *transfer = &unit->transfer;\n" if top else "")
    TR=lambda: R(["transfer->","transfer->","transfer->","unit->transfer."])
    F=R(["(state == 2 * STEP || state == 3 * STEP) && status == 0xc000003e","status == 0xc000003e && (state == 2 * STEP || state == 3 * STEP)"])
    a="		state += STEP;\n"; b3=f"		function_40b72c(&unit->transfer);\n		status = 0;\n		state += STEP;\n"; c="		state = 5 * STEP;\n"
    x+=R([f"	if (status >= 0)\n{a}	else if ({F})\n	{{\n{b3}	}}\n	else\n{c}"])
    x+=R(["	unit->flags = unit->flags & ~STATE | state;\n","	unit->flags = state | unit->flags & ~STATE;\n","	unit->flags = (unit->flags & ~STATE) + state;\n","	unit->flags &= ~STATE;\n	unit->flags |= state;\n"])
    loc="" if top else "			s_transfer *transfer = &unit->transfer;\n"
    c5="	case 5 * STEP:\n		unit->flags &= ~STATE;\n		RemoveEntryList(data_480fd8.waiting.Flink);\n		irp->IoStatus.Information = stack->length;\n		irp->IoStatus.Status = status;\n		IofCompleteRequest(irp, 0);\n		function_40b710();\n		IoStartNextPacket(unit->device);\n		return;\n"
    bs=R(["unit->block_size","unit->block_size","unit->block_size","size"])
    pre="			dword size = unit->block_size;\n" if bs=="size" else ""
    H=TR()+"skip_head = "+R([f"{bs} - unit->head",f"-(long)unit->head + {bs}",f"{bs} - *&unit->head"])
    Tm=R([0,0,0,1,2,3])
    if Tm==0: T=TR()+f"skip_tail = {bs} - unit->tail"
    elif Tm==1: T="dword end = unit->block_size - unit->tail;\n			"+TR()+"skip_tail = end"
    elif Tm==2: T=TR()+"skip_tail = unit->block_size;\n			"+TR()+"skip_tail -= unit->tail"
    else: T="dword tail = unit->tail;\n			"+TR()+"skip_tail = unit->block_size - tail"
    B=TR()+R(["buffer = (byte *)stack->buffer_offset","buffer = *(byte **)&stack->buffer_offset"]); L=TR()+f"length = {bs}"
    O=R(["offset = stack->offset - "+TR()+"skip_head","offset = stack->offset;\n			offset -= "+TR()+"skip_head","offset = stack->offset - (unit->block_size - unit->head)"])
    K=TR()+"command.code[0] = 0x2a"; D=TR()+"direction = 6"
    # order of the statements, a few moves from the natural one
    seq=[K,D,H,T,B,L,O]
    for _ in range(R([0,0,0,1,2])):
        i=R(list(range(7))); j=R(list(range(7))); seq.insert(j,seq.pop(i))
    c4="	case 4 * STEP:\n		{\n"+loc+pre+''.join("			"+q+";\n" for q in seq)+"		}\n		break;\n"
    e3=R(["offset = stack->offset + stack->length","offset = stack->length + stack->offset"])
    c3="	case 3 * STEP:\n		{\n"+loc+"			"+TR()+"buffer = data_480fd8.block + "+TR()+"length;\n			"+TR()+"length = unit->tail;\n			"+e3+";\n		}\n		break;\n"
    c2="	case 2 * STEP:\n		{\n"+loc+"			"+TR()+"direction = 1;\n			"+TR()+"command.code[0] = 0x28;\n			"+TR()+"buffer = data_480fd8.block;\n			"+R([TR()+"length = unit->block_size - unit->head;\n			offset = stack->offset - "+TR()+"length;\n","dword part = unit->block_size - unit->head;\n			"+TR()+"length = part;\n			offset = stack->offset - part;\n"])+"		}\n		break;\n"
    o=R([[0,1,2,3],[1,0,2,3],[3,2,1,0],[2,1,0,3],[1,2,3,0]]); cs=[c5,c4,c3,c2]
    x+="	switch (state)\n	{\n"+''.join(cs[q] for q in o)+"	default:\n		return;\n	}\n"
    fin="" if top else "	s_transfer *transfer = &unit->transfer;\n"
    sh=R([0,0,1])
    S="unit->block_shift"
    x+=fin+"	"+TR()+f"command.address = function_40b656(offset >> {S});\n	"+TR()+f"command.count = swap_word((word)("+TR()+f"length >> {S}));\n	function_40d70e(unit);\n}}\n"
    return x
