#include "../PersianText.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
int main(){
 char out[128];
 assert(PersianText::shape("با",out,sizeof(out)));
 assert(strcmp(out,"\xEF\xBA\x91\xEF\xBA\x8E")==0);
 assert(PersianText::shape("ATS 123",out,sizeof(out))&&strcmp(out,"ATS 123")==0);
 assert(PersianText::shape("ب\xE2\x80\x8C" "ب",out,sizeof(out)));
 assert(strcmp(out,"\xEF\xBA\x8F\xE2\x80\x8C\xEF\xBA\x8F")==0);
 char tiny[3];assert(!PersianText::shape("سلام",tiny,sizeof(tiny))&&tiny[0]==0);
 assert(!PersianText::shape("\xF0\x80\x80\x80",out,sizeof(out)));
 puts("Persian shaping tests passed");
}
