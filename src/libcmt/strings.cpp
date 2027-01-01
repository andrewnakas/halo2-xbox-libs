// Strings of bytes: comparing without regard to case, cutting a text into parts (strtok), and, written by hand, copying, comparing and
// searching. Begin with _strnicmp, and with strncpy for the hand-written functions. The rest of those are assembly files: memcpy.asm,
// strchr.asm, strstr.asm, compare_ascii.asm.
// @flags /O1
#include "crt_lib.h"

extern "C"
{
	int __cdecl __ascii_strnicmp(const char *, const char *, size_t);       // compare_ascii.asm: for the locale "C"
	int __cdecl __ascii_stricmp(const char *, const char *);
}

// Compares at most `count` characters of two strings without regard to case. Returns 0 if they are equal, a negative number if `a` has
// the smaller character where they first differ, and a positive one if `b` has it.
// @retail 0x320504
extern "C" int __cdecl _strnicmp(const char *a, const char *b, size_t count)
{
	if (count)
	{
		if (g_character_locale == 0)
			return __ascii_strnicmp(a, b, count);
		int lower_a, lower_b;
		do
		{
			lower_a = tolower((unsigned char)*a++);
			lower_b = tolower((unsigned char)*b++);
		} while (--count && lower_a && lower_a == lower_b);
		return lower_a - lower_b;
	}
	return 0;
}

// Compares strings ignoring case. Returns zero for a match, negative if a sorts first and positive if b sorts first.
// @retail 0x3205a1
extern "C" int __cdecl _stricmp(const char *a, const char *b)
{
	if (g_character_locale == 0)
		return __ascii_stricmp(a, b);
	int lower_a, lower_b;
	do
	{
		lower_a = tolower((unsigned char)*a++);
		lower_b = tolower((unsigned char)*b++);
	} while (lower_a && lower_a == lower_b);
	return lower_a - lower_b;
}

// Cuts a text into parts at the characters in `delimiters`. The first call gives the text, the following ones null: each thread
// remembers where it goes on. Returns the next part, or null if there is none. The part is not a copy: a 0 is written over the
// delimiter after it.
// @retail 0x373202
extern "C" char *__cdecl strtok(char *text, const char *delimiters)
{
	unsigned char *p;
	const unsigned char *d = (const unsigned char *)delimiters;
	unsigned char *token;
	unsigned char set[k_set_size];  // of the delimiters
	int i;
	s_thread_data *thread = _getptd();
	// a bit for each delimiter
	for (i = 0; i < k_set_size; i++)
		set[i] = 0;
	do
		ADD_TO_SET(set, *d);
	while (*d++);
	if (text)
		p = (unsigned char *)text;
	else
		p = thread->next_token;
	// passes over the delimiters in front of the part, then goes to the one after it
	while (IN_SET(set, *p) && *p)
		p++;
	token = p;
	for (; *p; p++)
	{
		if (IN_SET(set, *p))
		{
			*p++ = 0;
			break;
		}
	}
	thread->next_token = p;
	if (token == p)
		return 0;
	return (char *)token;
}

// ---- written by hand

// Copies at most `count` characters and fills the rest up with zeros. There is no 0 at the end if the text has `count` characters or
// more. Returns `to`. It copies single bytes until `from` is aligned, then four at a time until one of them is the end.
// @asm 0x3203e0
extern "C" __declspec(naked) char *__cdecl strncpy(char *to, const char *from, size_t count)
{
	__asm
	{
		mov ecx, [esp + 12]            // count
		push edi
		test ecx, ecx
		je finish
		push esi
		push ebx
		mov ebx, ecx
		mov esi, [esp + 20]            // from
		test esi, 3
		mov edi, [esp + 16]            // to
		jne align_source
		shr ecx, 2
		jne copy_words
		jmp copy_tail
	align_source:   // Copy up to the first aligned word unless the string or the count ends first.
		mov al, [esi]
		add esi, 1
		mov [edi], al
		add edi, 1
		sub ecx, 1
		je full
		test al, al
		je ended_early
		test esi, 3
		jne align_source
		mov ebx, ecx
		shr ecx, 2
		jne copy_words
	last_bytes:     // A short remainder after the whole words goes through the byte loop.
		and ebx, 3
		je full
	copy_tail:
		mov al, [esi]
		add esi, 1
		mov [edi], al
		add edi, 1
		test al, al
		je pad_byte_next
		sub ebx, 1
		jne copy_tail
	full:
		mov eax, [esp + 16]
		pop ebx
		pop esi
		pop edi
		ret

	ended_early:                       // fill up with zeros: bytes to an aligned address first
		test edi, 3
		je pad_words
	pad_to_aligned:
		mov [edi], al
		add edi, 1
		sub ecx, 1
		je padded
		test edi, 3
		jne pad_to_aligned
	pad_words:
		mov ebx, ecx
		shr ecx, 2
		jne pad_word_loop
	pad_byte:
		mov [edi], al
		add edi, 1
	pad_byte_next:
		sub ebx, 1
		jne pad_byte
		pop ebx
		pop esi
	finish:
		mov eax, [esp + 8]
		pop edi
		ret

	store_word:     // A word with no zero can be copied intact.
		mov [edi], edx
		add edi, 4
		sub ecx, 1
		je last_bytes
	copy_words:
		// Is one of the four bytes zero? With 7efefeffh added, the lowest byte passes a carry on if it is not zero, and so does each byte
		// that gets one and is not zero itself. The bits 8, 16, 24 and 31 show the carries; strchr.asm tells more. If one is missing there is
		// a zero, or 80h in the highest byte: so each byte is tested then
		mov edx, 7efefeffh
		mov eax, [esi]
		add edx, eax
		xor eax, 0ffffffffh
		xor eax, edx
		mov edx, [esi]
		add esi, 4
		test eax, 81010100h
		je store_word
		test dl, dl
		je zero_in_0
		test dh, dh
		je zero_in_1
		test edx, 0ff0000h
		je zero_in_2
		test edx, 0ff000000h
		jne store_word
		mov [edi], edx
		jmp word_with_end
	zero_in_2:
		and edx, 0ffffh
		mov [edi], edx
		jmp word_with_end
	zero_in_1:
		and edx, 0ffh
		mov [edi], edx
		jmp word_with_end
	zero_in_0:
		xor edx, edx
		mov [edi], edx
	word_with_end:   // The word containing the terminator is complete. Fill any remaining words with zeros.
		add edi, 4
		xor eax, eax
		sub ecx, 1
		je words_padded
	pad_word_loop:
		xor eax, eax
	pad_word:
		mov [edi], eax
		add edi, 4
		sub ecx, 1
		jne pad_word
	words_padded:
		and ebx, 3
		jne pad_byte
	padded:
		mov eax, [esp + 16]
		pop ebx
		pop esi
		pop edi
		ret
	}
}

// Compares at most `count` characters of two strings. Returns 0 if they are equal, -1 if `a` has the smaller character where they first
// differ, and 1 if `b` has it.
// @asm 0x321340
extern "C" __declspec(naked) int __cdecl strncmp(const char *a, const char *b, size_t count)
{
	__asm
	{
		push ebp
		mov ebp, esp
		push edi
		push esi
		push ebx
		mov ecx, [ebp + 16]            // count
		jecxz finish
		mov ebx, ecx
		mov edi, [ebp + 8]             // a
		mov esi, edi
		xor eax, eax
		repne scasb                    // length of a with its end, at most count
		neg ecx
		add ecx, ebx
		mov edi, esi
		mov esi, [ebp + 12]            // b
		repe cmpsb
		mov al, [esi - 1]
		xor ecx, ecx
		cmp al, [edi - 1]
		ja a_less
		je finish
		sub ecx, 2
	a_less:
		not ecx
	finish:
		mov eax, ecx
		pop ebx
		pop esi
		pop edi
		leave
		ret
	}
}

// Makes a set of characters from the string `set`, the second argument: puts k_set_size zeros on the stack, a bit for each of the 256
// characters, and sets the bits of those in the string. The upper bytes of eax are 0 afterward.
#define MAKE_SET \
	__asm xor eax, eax \
	__asm push eax \
	__asm push eax \
	__asm push eax \
	__asm push eax \
	__asm push eax \
	__asm push eax \
	__asm push eax \
	__asm push eax \
	__asm mov edx, [ebp + 12] \
	__asm align 4 \
	__asm next_in_set: \
	__asm mov al, [edx] \
	__asm or al, al \
	__asm je set_done \
	__asm add edx, 1 \
	__asm bts [esp], eax \
	__asm jmp next_in_set \
	__asm set_done:

// Returns how many characters at the start of `text` belong to `set`, a string.
// @asm 0x3218f0
extern "C" __declspec(naked) unsigned int __cdecl strspn(const char *text, const char *set)
{
	__asm
	{
		push ebp
		mov ebp, esp
		push esi
		MAKE_SET
		mov esi, [ebp + 8]             // text
		or ecx, -1
		align 4
	next:
		add ecx, 1
		mov al, [esi]
		or al, al
		je finish
		add esi, 1
		bt [esp], eax
		jc next
	finish:
		mov eax, ecx
		add esp, k_set_size
		pop esi
		leave
		ret
	}
}

// Returns the address of the first character of `text` that belongs to `set`, or null if there is none.
// @asm 0x321940
extern "C" __declspec(naked) char *__cdecl strpbrk(const char *text, const char *set)
{
	__asm
	{
		push ebp
		mov ebp, esp
		push esi
		MAKE_SET
		mov esi, [ebp + 8]             // text
		align 4
	next:
		mov al, [esi]
		or al, al
		je finish                      // al is 0: not found
		add esi, 1
		bt [esp], eax
		jnc next
		lea eax, [esi - 1]
	finish:
		add esp, k_set_size
		pop esi
		leave
		ret
	}
}

// Returns the address of the last `c` in the text, or null if there is none. With 0 for `c` it finds the end. It looks for the end
// first and goes backward from there.
// @asm 0x321fa0
extern "C" __declspec(naked) char *__cdecl strrchr(const char *text, int c)
{
	__asm
	{
		push ebp
		mov ebp, esp
		push edi
		mov edi, [ebp + 8]             // text
		xor eax, eax
		or ecx, -1
		repne scasb                    // to its end; ecx counts down from -1 meanwhile
		add ecx, 1
		neg ecx                        // the length with the 0
		sub edi, 1
		mov al, [ebp + 12]             // c
		std                            // backward
		repne scasb
		add edi, 1
		cmp [edi], al
		je found
		xor eax, eax
		jmp finish
	found:
		mov eax, edi
	finish:
		cld
		pop edi
		leave
		ret
	}
}
