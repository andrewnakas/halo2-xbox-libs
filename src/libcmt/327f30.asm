; C runtime: a mathematical function reports an error. eax: kind of error, ecx: name of the function, edx: its number,
; st: the result so far; the new one comes back in st. The control word and the arguments are on the stack.

	.686
	.model flat

	extern __87except:near

error_kind	textequ <dword ptr [ebp - 20h]>   ; the structure for _87except begins here
error_name	textequ <dword ptr [ebp - 1ch]>
error_x_low	textequ <dword ptr [ebp - 18h]>
error_x_high	textequ <dword ptr [ebp - 14h]>
error_y_low	textequ <dword ptr [ebp - 10h]>
error_y_high	textequ <dword ptr [ebp - 0ch]>
error_result	textequ <qword ptr [ebp - 8]>
saved_control	textequ <word ptr [ebp + 8]>   ; control word of the caller, pushed by the function

_TEXT	segment para public 'CODE'
; two arguments
; @asm 0x327f30
	public __startTwoArgErrorHandling
__startTwoArgErrorHandling	proc near
	push ebp
	mov ebp, esp
	add esp, -20h
	mov error_kind, eax
	mov eax, [ebp + 18h]
	mov error_y_low, eax
	mov eax, [ebp + 1ch]
	mov error_y_high, eax
	jmp common
; one argument
	public _function_327f47
_function_327f47::
	push ebp
	mov ebp, esp
	add esp, -20h
	mov error_kind, eax
common:
	fstp error_result
	mov error_name, ecx
	mov eax, [ebp + 10h]
	mov ecx, [ebp + 14h]
	mov error_x_low, eax
	mov error_x_high, ecx
	lea eax, [ebp + 8]
	lea ecx, [ebp - 20h]
	push eax
	push ecx
	push edx
	call __87except
	add esp, 0ch
	fld error_result
	cmp saved_control, 27fh
	je control_usual
	fldcw saved_control
control_usual:
	leave
	ret
__startTwoArgErrorHandling	endp
_TEXT	ends
	end
