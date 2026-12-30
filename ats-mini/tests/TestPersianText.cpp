#include "../PersianText.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
int main(){
 char out[128];
 assert(PersianText::shape("با",out,sizeof(out)));
 assert(strcmp(out,"\\xEF\\xBA\\x91\\xEF\\xBA\\x8E")==0);
 assert(PersianText::shape("ATS 123",out,sizeof(out))&&strcmp(out,"ATS 123")==0);
 assert(PersianText::shape("ب\\xE2\\x80\\x8C" "ب",out,sizeof(out)));
 assert(strcmp(out,"\\xEF\\xBA\\x8F\\xE2\\x80\\x8C\\xEF\\xBA\\x8F")==0);
 char visual[128];
 const char shaped[]="\\xEF\\xBA\\x91\\xEF\\xBA\\x8E";
 assert(PersianText::visualOrder(shaped,visual,sizeof(visual)));
 assert(strcmp(visual,"\\xEF\\xBA\\x8E\\xEF\\xBA\\x91")==0);
 const char mixed[]="\\xEF\\xBA\\x91\\xEF\\xBA\\x8E AM 12";
 assert(PersianText::visualOrder(mixed,visual,sizeof(visual)));
 assert(strcmp(visual,"AM 12 \\xEF\\xBA\\x8E\\xEF\\xBA\\x91")==0);
 assert(PersianText::shape("ۀ",out,sizeof(out)));
 assert(strcmp(out,"\\xEF\\xAE\\xA4")==0);
 assert(PersianText::shape("ی",out,sizeof(out)));
 assert(strcmp(out,"\\xEF\\xBB\\xB1")==0); // Farsi Yeh uses the bundled supported Yeh glyph.
 assert(PersianText::shape("ي",out,sizeof(out)));
 assert(strcmp(out,"\\xEF\\xBB\\xB1")==0);
 assert(PersianText::shape("نی",out,sizeof(out)));
 assert(strcmp(out,"\\xEF\\xBB\\xA7\\xEF\\xBB\\xB2")==0);
 assert(PersianText::visualOrder(out,visual,sizeof(visual)));
 assert(strcmp(visual,"\\xEF\\xBB\\xB2\\xEF\\xBB\\xA7")==0);
 const char marked[]="\\xEF\\xBA\\x8F\\xD9\\x8E";
 assert(PersianText::visualOrder(marked,visual,sizeof(visual)));
 assert(strcmp(visual,marked)==0);
 // Strict UTF-8 regression cases: truncated sequences, bad continuations,
 // overlong encodings, surrogates, and code points beyond Unicode's limit.
 assert(!PersianText::shape("\\xC2",out,sizeof(out)));
 assert(!PersianText::shape("\\xE2\\x82",out,sizeof(out)));
 assert(!PersianText::shape("\\xF0\\x9F\\x92",out,sizeof(out)));
 assert(!PersianText::shape("\\xE2\\x28\\xA1",out,sizeof(out)));
 assert(!PersianText::shape("\\xF0\\x80\\x80\\x80",out,sizeof(out)));
 assert(!PersianText::shape("\\xED\\xA0\\x80",out,sizeof(out)));
 assert(!PersianText::shape("\\xF4\\x90\\x80\\x80",out,sizeof(out)));
 assert(!PersianText::visualOrder("\\xE2\\x82",visual,sizeof(visual)));
 // Valid four-byte UTF-8 remains intact through both bounded passes.
 const char emoji[]="\\xF0\\x9F\\x93\\xBB";
 assert(PersianText::shape(emoji,out,sizeof(out))&&strcmp(out,emoji)==0);
 assert(PersianText::visualOrder(emoji,visual,sizeof(visual))&&strcmp(visual,emoji)==0);
 char tiny[3];assert(!PersianText::shape("سلام",tiny,sizeof(tiny))&&tiny[0]==0);
 puts("Persian shaping tests passed");
}
