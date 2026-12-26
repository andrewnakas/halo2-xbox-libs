// Online library: reading one attribute of a finished query (a value, or a string attachment to download), and the
// attribute buffer a query sends: creating it, freeing it, adding an attribute.
// @flags /O1 /Oi
#include "xl.h"

typedef unsigned short wchar;

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	unsigned int __cdecl wcslen(const wchar *);
	char *strncpy(char *, const char *, unsigned int);
	int __stdcall MultiByteToWideChar(dword, dword, const char *, int, wchar *, int);
	int __stdcall WideCharToMultiByte(dword, dword, const wchar *, int, char *, int, const char *, long *);
}

#pragma pack(push, 1)
struct s_attribute { byte id; byte type; word offset; };       // the offset is the value itself for small types

struct s_results                  // the reply of a query
{
	byte unknown_00[0x46];
	word result_count;            // 0x46
	byte unknown_48[0x10];
	word count;                   // 0x58
	word unknown_5a;
	s_attribute attributes[1];    // 0x5c, then the data they refer to
};

struct s_attachment { dword size; byte flags; byte unknown_05[7]; char name[1]; };

struct s_file_info { dword size; dword flags; dword kind; };

struct s_file                     // 0x10c bytes: a file sent with an attribute
{
	dword field_0;
	word index;                   // 0x4
	word unknown_06;
	union
	{
		char path[0x104];
		const void *data;
	};
};

struct s_context                  // the attributes to send
{
	dword field_0;
	qword id;                     // 0x4
	dword field_c;
	dword field_10;
	dword flags;                  // 0x14
	byte *data;                   // 0x18
	word capacity;                // 0x1c
	word limit;                   // 0x1e
	word field_20;
	word file_count;              // 0x22
	s_file files[16];             // 0x24
	byte kind;                    // 0x10e4
	word count;                   // 0x10e5
	word used;                    // 0x10e7
	union { word key; s_attribute attribute; } items[1];   // 0x10e9
};
#pragma pack(pop)

struct s_query { byte unknown_00[0x10]; long state; dword field_14; dword unknown_18; dword request; };

struct c_client
{
	HRESULT function_3a85d4(s_query *query, word key, dword size, void *value, dword *value_size, dword *value_flags);
	HRESULT function_3a87b3(s_query *query, word key, void *buffer, dword size, dword, dword);
	HRESULT function_3a88c7(dword a, dword b, dword c, dword d);
	HRESULT function_3a88e3(byte kind, word limit, word capacity, qword id, dword flags, word field_20, s_context **out);
	HRESULT function_3a89dd(s_context *context);
	HRESULT function_3a8a17(s_context *context, word key, dword size, const void *value, dword flags);

	HRESULT function_3b9d63(void *request, s_results **data, dword *size, qword *start, qword *end, dword *status, long);
	void *function_3c209b(dword size, dword tag);
	void function_3c20d2(void *, dword tag);
	HRESULT function_3c6f4d(long, dword, const wchar *name, void *buffer, dword size, long, dword, dword);
};

HRESULT __stdcall function_3c70c5(dword, dword, dword, dword, long, long);

HRESULT c_client::function_3a85d4(s_query *query, word key, dword size, void *value, dword *value_size, dword *value_flags)
{
	s_results *results;
	dword attached;
	dword status;
	dword results_size;
	qword end, start;
	if (this == 0)
		return 0x80150005;
	results = 0;
	attached = 0;
	if (query->state != 2)
		return 0x80150009;
	HRESULT result = function_3b9d63(&query->request, &results, &results_size, &start, &end, &status, 0);
	if (FAILED(result))
		return result;
	if (value_size != 0)
		*value_size = 0;
	result = 0x80155a03;
	if (results->result_count > 0)
	{
		word count = results->count;
		byte *data = (byte *)&results->attributes[count];
		for (word i = 0; i < count; i++)
		{
			if (results->attributes[i].id == (byte)key)
			{
				s_attribute *attribute = &results->attributes[i];
				word type = attribute->type;
				if ((byte)type != (byte)(key >> 8))
				{
					result = 0x8015000c;
					goto done;
				}
				const void *source;
				dword length;
				long flag;
				switch ((byte)type)
				{
				case 1:
					length = 0;
					source = 0;
					break;
				case 2:
					length = 1;
					source = &attribute->offset;
					break;
				case 3:
					length = 2;
					source = &attribute->offset;
					break;
				case 4:
				case 11:
					length = 4;
					source = data + attribute->offset;
					break;
				case 6:
					{
						byte *text = data + attribute->offset;
						int written = MultiByteToWideChar(0xfde9, 0, (char *)text + 2, *(word *)text, (wchar *)value, size >> 1);
						if (written < 0)
						{
							result = 0x80004005;
							goto done;
						}
						source = 0;
						length = written;
						break;
					}
				case 5:
				case 7:
					length = 8;
					source = data + attribute->offset;
					break;
				case 8:
					{
						byte *blob = data + attribute->offset;
						length = *(word *)blob;
						source = blob + 2;
						break;
					}
				case 9:
					{
						s_attachment *file = (s_attachment *)(data + attribute->offset);
						length = file->size;
						source = 0;
						attached = *(dword *)&file->flags;
						break;
					}
				case 10:
					flag = *(byte *)&attribute->offset != 0;
					length = 4;
					source = &flag;
					break;
				default:
					source = 0;
					length = 0;
					break;
				}
				if (attribute->type == 9)
					result = 0x80155a02;
				else if (size >= length)
				{
					if (source != 0)
						memcpy(value, source, length);
					result = 0;
				}
				else
					result = 0x80150001;
				if (value_size != 0)
					*value_size = length;
				if (value_flags != 0)
					*value_flags = attached;
				goto done;
			}
		}
	}
done:
	return result;
}

HRESULT c_client::function_3a87b3(s_query *query, word key, void *buffer, dword size, dword field_18, dword field_1c)
{
	s_results *results;
	dword results_size;
	dword status;
	qword end, start;
	wchar name[0x100];
	if (this == 0)
		return 0x80150005;
	results = 0;
	if (query->state != 2)
		return 0x80150009;
	HRESULT result = function_3b9d63(&query->request, &results, &results_size, &start, &end, &status, 0);
	if (FAILED(result))
		goto done;
	result = 0x80155a03;
	if (results->result_count > 0)
	{
		word count = results->count;
		byte *data = (byte *)&results->attributes[count];
		for (word i = 0; i < count; i++)
		{
			if (results->attributes[i].id == (byte)key)
			{
				s_attribute *attribute = &results->attributes[i];
				if (attribute->type != 9)
				{
					result = 0x8015000c;
					goto done;
				}
				s_attachment *file = (s_attachment *)(data + attribute->offset);
				if (file->flags & 2)
				{
					result = 0x8015000c;
					goto done;
				}
				if (file->size > size)
				{
					result = 0x80150001;
					goto done;
				}
				if (MultiByteToWideChar(0, 0, file->name, -1, name, 0x100) <= 1)
				{
					result = 0x80150007;
					goto done;
				}
				result = function_3c6f4d(2, query->field_14, name, buffer, size, 0, field_18, field_1c);
				goto done;
			}
		}
	}
done:
	return result;
}

HRESULT c_client::function_3a88c7(dword a, dword b, dword c, dword d)
{
	return function_3c70c5(a, b, c, d, 0, 0);
}

HRESULT c_client::function_3a88e3(byte kind, word limit, word capacity, qword id, dword flags, word field_20, s_context **out)
{
	HRESULT result;
	s_context *context = 0;
	if (this == 0)
		return 0x80150005;
	switch (kind)
	{
	case 1:
		result = 0;
		break;
	case 2:
		result = 0;
		break;
	case 3:
		result = 0;
		break;
	case 4:
		if (!(flags & 0x40))
		{
			result = 0x80070057;
			goto done;
		}
		result = 0;
		break;
	case 5:
		if (!(flags & 0x80))
		{
			result = 0x80070057;
			goto done;
		}
		result = 0;
		break;
	case 6:
		if (!(flags & 0x80))
		{
			result = 0x80070057;
			goto done;
		}
		result = 0;
		break;
	case 7:
		result = 0x80070057;
		goto done;
	default:
		result = 0;
		break;
	}
	context = (s_context *)function_3c209b(limit * sizeof(s_attribute) + 0x10e9, 0x93);
	if (context == 0)
	{
		result = 0x80150008;
		goto done;
	}
	context->id = id;
	context->flags = flags;
	context->field_0 = 0;
	context->field_c = 0;
	context->field_10 = 0;
	if (capacity > 0)
		context->capacity = capacity;
	else
		context->capacity = 0x80;
	context->data = (byte *)function_3c209b(context->capacity, 0x93);
	if (context->data == 0)
	{
		result = 0x80150008;
		goto done;
	}
	context->field_20 = field_20;
	context->kind = kind;
	context->limit = limit;
	context->file_count = 0;
	context->count = 0;
	context->used = 0;
	*out = context;
	result = 0;
	goto exit;
done:
	if (FAILED(result))
	{
		if (context != 0)
			function_3c20d2(context, 0x20);
	}
exit:
	return result;
}

HRESULT c_client::function_3a89dd(s_context *context)
{
	if (this == 0)
		return 0x80150005;
	if (context->data != 0)
		function_3c20d2(context->data, 0x93);
	function_3c20d2(context, 0x93);
	return 0;
}

HRESULT c_client::function_3a8a17(s_context *context, word key, dword value_size, const void *value, dword flags)
{
	HRESULT result;
	if (this == 0)
		return 0x80150005;
	word size = 0;
	const void *source;
	s_file_info info;
	s_attribute *item = &context->items[context->count].attribute;
	*(word *)item = key;
	switch ((byte)(key >> 8))
	{
	case 1:
		item->offset = 0;
		break;
	case 2:
		item->offset = 0;
		*(byte *)&item->offset = *(byte *)value;
		break;
	case 3:
		item->offset = *(word *)value;
		break;
	case 4:
	case 11:
		size = 4;
		source = value;
		break;
	case 6:
	{
		int length = wcslen((const wchar *)value) + 1;
		size = WideCharToMultiByte(0xfde9, 0, (const wchar *)value, length, 0, 0, 0, 0) + 2;
		source = value;
		break;
	}
	case 5:
	case 7:
		size = 8;
		source = value;
		break;
	case 8:
		size = value_size + 2;
		source = value;
		goto check;
	case 9:
		if (context->file_count >= 16)
		{
			result = 0x80150001;
			goto done;
		}
		context->files[context->file_count].field_0 = 0;
		context->files[context->file_count].index = context->count;
		if (flags & 2)
		{
			strncpy(context->files[context->file_count].path, (const char *)value, sizeof(context->files[0].path));
			info.size = 0;
		}
		else
		{
			context->files[context->file_count].data = value;
			info.size = value_size;
		}
		context->file_count++;
		info.flags = flags;
		info.kind = 0x44;
		size = 0x50;
		source = 0;
		break;
	case 10:
		item->offset = 0;
		if (*(long *)value != 0)
			*(byte *)&item->offset = 1;
		else
			*(byte *)&item->offset = 0;
		break;
	}
check:
	if (size > 0)
	{
		word left = context->capacity - context->used;
		if (left < size)
		{
			word capacity = context->capacity - left + size;
			if (capacity + context->count * sizeof(s_attribute) + 8 > 0x1000)
			{
				result = 0x80155a08;
				goto done;
			}
			byte *data = (byte *)function_3c209b(capacity, 0x93);
			if (data == 0)
			{
				result = 0x80150008;
				goto done;
			}
			memcpy(data, context->data, context->used);
			function_3c20d2(context->data, 0x93);
			context->data = data;
			context->capacity = capacity;
		}
		word offset = context->used;
		item->offset = offset;
		switch (item->type)
		{
		case 6:
		{
			byte *to = context->data + offset;
			*(word *)to = size - 2;
			WideCharToMultiByte(0xfde9, 0, (const wchar *)source, value_size >> 1, (char *)to + 2, size, 0, 0);
			break;
		}
		case 8:
		{
			byte *to = context->data + offset;
			*(word *)to = (word)value_size;
			memcpy(to + 2, source, (word)value_size);
			break;
		}
		case 9:
			*(s_file_info *)(context->data + offset) = info;
			break;
		default:
			memcpy(context->data + offset, source, size);
			break;
		}
	}
	context->count++;
	context->used += size;
	result = 0;
done:
	return result;
}
