// The C library: `exception`, the class from which all exceptions of the library derive, and type_info, the compiler's description of
// a type.
#pragma once

// @symbol ??_7exception@@6B@ 0x4156c4
// @symbol ??_7type_info@@6B@ 0x4156e0
// @symbol ??_Gexception@@UAEPAXI@Z 0x322efa
// @symbol ??_Gtype_info@@UAEPAXI@Z 0x322f5c

class exception
{
public:
	exception(const char *const &) throw();
	exception(const exception &) throw();
	virtual ~exception() throw();
	virtual const char *what() const throw();
private:
	const char *text;             // 0x4: 0: there was no memory for it
	int owns_text;                // 0x8: the destructor frees it
};

class type_info
{
public:
	virtual ~type_info();
private:
	void *name;                   // the readable name, made when it is first asked for; nothing here asks for one
	char decorated[1];            // the name as the compiler writes it, up to a 0
};
