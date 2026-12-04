#include "kb_profile.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct field {const char*name;size_t offset;bool integer;} field;
#define PF(name) {#name,offsetof(kb_physics_profile,name),false}
static const field fields[]={PF(ball_radius),PF(ball_mass),PF(table_half_width),PF(table_half_length),PF(pocket_radius),PF(gravity),PF(ball_restitution),PF(cushion_restitution),PF(contact_friction),PF(sliding_friction),PF(rolling_friction),PF(spinning_friction),PF(slide_speed),PF(sleep_linear_speed),PF(sleep_angular_speed),{"sleep_ticks",offsetof(kb_physics_profile,sleep_ticks),true},PF(toi_epsilon),PF(simultaneous_epsilon),PF(collision_slop),PF(correction_cap)};
#undef PF
static void fail(char*e,size_t n,const char*m){if(e&&n)(void)snprintf(e,n,"%s",m);}
static void ws(const char**p,const char*end){while(*p<end&&isspace((unsigned char)**p))++*p;}
static bool quoted(const char**p,const char*end,char*out,size_t cap){size_t n=0;if(*p>=end||*(*p)++!='"')return false;while(*p<end&&**p!='"'){unsigned char c=(unsigned char)*(*p)++;if(c<' '||c=='\\'||n+1>=cap)return false;out[n++]=(char)c;}if(*p>=end)return false;++*p;out[n]='\0';return true;}
static bool reasonable(const kb_physics_profile*p){return p->ball_radius>=.02&&p->ball_radius<=.04&&p->ball_mass>=.1&&p->ball_mass<=.3&&p->table_half_width>=.5&&p->table_half_width<=1.0&&p->table_half_length>=1.0&&p->table_half_length<=2.0&&p->pocket_radius>=.04&&p->pocket_radius<=.1&&p->gravity>=9.0&&p->gravity<=10.0&&p->sliding_friction<=1&&p->rolling_friction<=.1&&p->spinning_friction<=.2&&p->slide_speed<=1&&p->sleep_linear_speed<=.1&&p->sleep_angular_speed<=2&&p->sleep_ticks<=600&&p->toi_epsilon<=1e-4&&p->simultaneous_epsilon<=1e-3&&p->collision_slop<=1e-3&&p->correction_cap<=.02;}
bool kb_physics_profile_parse_json(const char*j,size_t len,kb_physics_profile*out,char*e,size_t en)
{const char*p=j,*end;kb_physics_profile value={0};uint32_t seen=0;bool schema=false,units=false,version=false;if(!j||!out||len==0||len>16384){fail(e,en,"profile size invalid");return false;}end=j+len;ws(&p,end);if(p>=end||*p++!='{'){fail(e,en,"expected object");return false;}for(;;){char key[48],str[32];double number;char*number_end;unsigned index;ws(&p,end);if(p<end&&*p=='}'){++p;break;}if(!quoted(&p,end,key,sizeof key)){fail(e,en,"invalid field name");return false;}ws(&p,end);if(p>=end||*p++!=':'){fail(e,en,"expected colon");return false;}ws(&p,end);
 if(strcmp(key,"schema")==0||strcmp(key,"units")==0){if(!quoted(&p,end,str,sizeof str)){fail(e,en,"expected string");return false;}if(strcmp(key,"schema")==0){if(schema||strcmp(str,"kilix-billiards-physics")!=0){fail(e,en,"invalid schema");return false;}schema=true;}else{if(units||strcmp(str,"SI")!=0){fail(e,en,"units must be SI");return false;}units=true;}}
 else{errno=0;number=strtod(p,&number_end);if(errno||number_end==p||number_end>end||!isfinite(number)){fail(e,en,"invalid number");return false;}p=number_end;if(strcmp(key,"version")==0){if(version||(number!=1.0&&number!=2.0&&number!=3.0)){fail(e,en,"unsupported profile version");return false;}version=true;}else{for(index=0;index<sizeof fields/sizeof fields[0];++index)if(strcmp(key,fields[index].name)==0)break;if(index==sizeof fields/sizeof fields[0]||seen&(UINT32_C(1)<<index)){fail(e,en,"unknown or duplicate field");return false;}seen|=UINT32_C(1)<<index;if(fields[index].integer){if(number<1||number>65535||floor(number)!=number){fail(e,en,"invalid integer field");return false;}*(uint16_t*)((unsigned char*)&value+fields[index].offset)=(uint16_t)number;}else *(double*)((unsigned char*)&value+fields[index].offset)=number;}}
 ws(&p,end);if(p<end&&*p==','){++p;continue;}if(p<end&&*p=='}'){++p;break;}fail(e,en,"expected comma or object end");return false;}
 ws(&p,end);if(p!=end||!schema||!units||!version||seen!=(UINT32_C(1)<<(sizeof fields/sizeof fields[0]))-1u||!kb_physics_profile_valid(&value)||!reasonable(&value)){fail(e,en,"missing or out-of-range profile field");return false;}*out=value;return true;}
bool kb_physics_profile_load(const char*path,kb_physics_profile*out,char*e,size_t en)
{FILE*f;char*data;long size;bool ok;if(!path||!*path||!out){fail(e,en,"profile path invalid");return false;}f=fopen(path,"rb");if(!f){fail(e,en,"cannot open physics profile");return false;}if(fseek(f,0,SEEK_END)||((size=ftell(f))<=0)||size>16384||fseek(f,0,SEEK_SET)){fclose(f);fail(e,en,"profile size invalid");return false;}data=malloc((size_t)size);if(!data){fclose(f);fail(e,en,"out of memory");return false;}ok=fread(data,1,(size_t)size,f)==(size_t)size&&!ferror(f);fclose(f);if(ok)ok=kb_physics_profile_parse_json(data,(size_t)size,out,e,en);else fail(e,en,"cannot read physics profile");free(data);return ok;}
uint64_t kb_physics_profile_hash(const kb_physics_profile*p){uint64_t h=UINT64_C(1469598103934665603),bits;if(!kb_physics_profile_valid(p))return 0;for(size_t i=0;i<sizeof fields/sizeof fields[0];++i){if(fields[i].integer)bits=*(const uint16_t*)((const unsigned char*)p+fields[i].offset);else memcpy(&bits,(const unsigned char*)p+fields[i].offset,sizeof bits);for(unsigned b=0;b<8;++b){h^=(uint8_t)(bits>>(b*8));h*=UINT64_C(1099511628211);}}return h;}

unsigned kb_physics_profile_canonical_version(const kb_physics_profile*p)
{uint64_t h=kb_physics_profile_hash(p);kb_physics_profile v1=kb_physics_profile_v1(),v2=kb_physics_profile_v2(),v3=kb_physics_profile_v3();if(!h)return 0;if(h==kb_physics_profile_hash(&v3))return 3;if(h==kb_physics_profile_hash(&v2))return 2;if(h==kb_physics_profile_hash(&v1))return 1;return 0;}
