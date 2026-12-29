; Writes n bytes of filler, 1 to 15, as Intel's C compiler puts them between functions and in front of loops, so that what follows is where
; the original has it. They are instructions that do nothing, `nop`, `mov esi, esi`, `lea esi, [esi]` and `lea edi, [edi]`. They are written as
; data because MASM has no spelling for these forms of `lea` (an index byte without an index, or a displacement of 0).

fill	macro n
	if n eq 1
	db 90h
	elseif n eq 2
	db 8bh, 0f6h
	elseif n eq 3
	db 8dh, 76h, 0
	elseif n eq 4
	db 8dh, 74h, 26h, 0
	elseif n eq 5
	db 90h, 8dh, 74h, 26h, 0
	elseif n eq 6
	db 8dh, 0b6h, 0, 0, 0, 0
	elseif n eq 7
	db 8dh, 0b4h, 26h, 0, 0, 0, 0
	elseif n eq 8
	db 90h, 8dh, 0b4h, 26h, 0, 0, 0, 0
	elseif n eq 9
	db 8bh, 0f6h, 8dh, 0bch, 27h, 0, 0, 0, 0
	elseif n eq 10
	db 8dh, 76h, 0, 8dh, 0bch, 27h, 0, 0, 0, 0
	elseif n eq 11
	db 8dh, 74h, 26h, 0, 8dh, 0bch, 27h, 0, 0, 0, 0
	elseif n eq 12
	db 8dh, 0b6h, 0, 0, 0, 0, 8dh, 0bfh, 0, 0, 0, 0
	elseif n eq 13
	db 8dh, 0b6h, 0, 0, 0, 0, 8dh, 0bch, 27h, 0, 0, 0, 0
	elseif n eq 14
	db 8dh, 0b4h, 26h, 0, 0, 0, 0, 8dh, 0bch, 27h, 0, 0, 0, 0
	elseif n eq 15
	db 90h, 8dh, 0b4h, 26h, 0, 0, 0, 0, 8dh, 0bch, 27h, 0, 0, 0, 0
	endif
	endm
