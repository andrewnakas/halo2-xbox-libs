// C library: the class that every library exception comes from, and the type information the compiler refers to.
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
	const char *text;             // 0x4: 0: "Unknown exception"
	int owns_text;                // 0x8
};

class type_info
{
public:
	virtual ~type_info();
private:
	void *name;                   // the readable name, made when it is first asked for
	char decorated[1];
};
