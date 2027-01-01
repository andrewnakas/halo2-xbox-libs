// The functions of src/xonlines that the test can name.
#include "console.h"

#define EACH_FUNCTION(X) \
	X(XcsCreateSignatureFile) X(XcsSetSignatureFileInformationEx) X(XcsRegisterSignatureWithData) X(XcsWriteSignatureFile) X(XNetGetEthernetLinkStatus)

#define DECLARE(name) void name();
extern "C" { EACH_FUNCTION(DECLARE) }

#define ENTRY(name) FUNCTION(name),
static const s_function k_functions[] = { EACH_FUNCTION(ENTRY) };
KNOWN_FUNCTIONS(k_functions)
