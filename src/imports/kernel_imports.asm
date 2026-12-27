; The import stubs that the linker takes from the kernel's import library: one indirect jump for each imported function that code calls
; without the declspec. Nothing but this instruction exists for them, so they are assembly.
; The number behind a name is the address of the jump. Callers use the plain name of the kernel's function.
	.686
	.model flat

; @asm 0x2d15ea
	extern __imp__MmFreeContiguousMemory@4:dword
; @asm 0x2d6f84
	extern __imp__XcSHAFinal@8:dword
; @asm 0x2d6f8a
	extern __imp__XcSHAUpdate@12:dword
; @asm 0x2d6f90
	extern __imp__XcSHAInit@4:dword
; @asm 0x2d6f96
	extern __imp__XcHMAC@28:dword
; @asm 0x2d6f9c
	extern __imp__ExQueryNonVolatileSetting@20:dword
; @asm 0x3303f3
	extern __imp__KeQuerySystemTime@4:dword
; @asm 0x36d1dc
	extern __imp__RtlUnwind@16:dword
; @asm 0x36d1e2
	extern __imp__DbgPrint:dword
; @asm 0x36d1e8
	extern __imp__XcRC4Crypt@12:dword
; @asm 0x36d1ee
	extern __imp__XcRC4Key@12:dword
; @asm 0x36d1f4
	extern __imp__XcBlockCryptCBC@28:dword
; @asm 0x36d1fa
	extern __imp__XcKeyTable@12:dword
; @asm 0x36d200
	extern __imp__XcDESKeyParity@8:dword
; @asm 0x36d206
	extern __imp__XcModExp@20:dword
; @asm 0x36d20c
	extern __imp__XcVerifyPKCS1Signature@12:dword
; @asm 0x36d212
	extern __imp__XcPKGetKeyLen@4:dword

_TEXT	segment para public 'CODE'
	public physical_memory_free
physical_memory_free proc near	; _MmFreeContiguousMemory@4
	jmp dword ptr [__imp__MmFreeContiguousMemory@4]
physical_memory_free endp
	public XcSHAFinal_2d6f84
XcSHAFinal_2d6f84 proc near	; _XcSHAFinal@8
	jmp dword ptr [__imp__XcSHAFinal@8]
XcSHAFinal_2d6f84 endp
	public XcSHAUpdate_2d6f8a
XcSHAUpdate_2d6f8a proc near	; _XcSHAUpdate@12
	jmp dword ptr [__imp__XcSHAUpdate@12]
XcSHAUpdate_2d6f8a endp
	public XcSHAInit_2d6f90
XcSHAInit_2d6f90 proc near	; _XcSHAInit@4
	jmp dword ptr [__imp__XcSHAInit@4]
XcSHAInit_2d6f90 endp
	public XcHMAC_2d6f96
XcHMAC_2d6f96 proc near	; _XcHMAC@28
	jmp dword ptr [__imp__XcHMAC@28]
XcHMAC_2d6f96 endp
	public ExQueryNonVolatileSetting_2d6f9c
ExQueryNonVolatileSetting_2d6f9c proc near	; _ExQueryNonVolatileSetting@20
	jmp dword ptr [__imp__ExQueryNonVolatileSetting@20]
ExQueryNonVolatileSetting_2d6f9c endp
	public get_system_time_3303f3
get_system_time_3303f3 proc near	; _KeQuerySystemTime@4
	jmp dword ptr [__imp__KeQuerySystemTime@4]
get_system_time_3303f3 endp
	public function_36d1dc
function_36d1dc proc near	; _RtlUnwind@16
	jmp dword ptr [__imp__RtlUnwind@16]
function_36d1dc endp
	public function_36d1e2
function_36d1e2 proc near	; _DbgPrint
	jmp dword ptr [__imp__DbgPrint]
function_36d1e2 endp
	public function_36d1e8
function_36d1e8 proc near	; _XcRC4Crypt@12
	jmp dword ptr [__imp__XcRC4Crypt@12]
function_36d1e8 endp
	public function_36d1ee
function_36d1ee proc near	; _XcRC4Key@12
	jmp dword ptr [__imp__XcRC4Key@12]
function_36d1ee endp
	public function_36d1f4
function_36d1f4 proc near	; _XcBlockCryptCBC@28
	jmp dword ptr [__imp__XcBlockCryptCBC@28]
function_36d1f4 endp
	public function_36d1fa
function_36d1fa proc near	; _XcKeyTable@12
	jmp dword ptr [__imp__XcKeyTable@12]
function_36d1fa endp
	public function_36d200
function_36d200 proc near	; _XcDESKeyParity@8
	jmp dword ptr [__imp__XcDESKeyParity@8]
function_36d200 endp
	public function_36d206
function_36d206 proc near	; _XcModExp@20
	jmp dword ptr [__imp__XcModExp@20]
function_36d206 endp
	public function_36d20c
function_36d20c proc near	; _XcVerifyPKCS1Signature@12
	jmp dword ptr [__imp__XcVerifyPKCS1Signature@12]
function_36d20c endp
	public function_36d212
function_36d212 proc near	; _XcPKGetKeyLen@4
	jmp dword ptr [__imp__XcPKGetKeyLen@4]
function_36d212 endp
_TEXT	ends
	end
