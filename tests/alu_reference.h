/* Independent arithmetic flag oracle, including unused flag-bit preservation. */
static volatile unsigned alu_failure_detail[6];
static unsigned alu_reference_check(void){
    static struct gb_s context;struct gb_s *gb=&context;unsigned a,b,c,low,f,result,flags;uint8_t value;
    memset(gb,0,sizeof(*gb));
    for(low=0;low<=15;low+=15)for(a=0;a<256;a++)for(b=0;b<256;b++)for(c=0;c<2;c++){
        f=low|(c<<4);gb->cpu_reg.a=(uint8_t)a;gb->cpu_reg.f.reg=(uint8_t)f;
        PGB_INSTR_ADC_R8(b,gb->cpu_reg.f.f_bits.c);
        result=a+b+c;flags=low|((result&255)?0:128)|(((a&15)+(b&15)+c>15)?32:0)|(result>255?16:0);
        if(gb->cpu_reg.a!=(uint8_t)result||gb->cpu_reg.f.reg!=flags)return 0x1000000|(a<<16)|(b<<8)|c;
        gb->cpu_reg.a=(uint8_t)a;gb->cpu_reg.f.reg=(uint8_t)f;
        PGB_INSTR_SBC_R8(b,gb->cpu_reg.f.f_bits.c);
        result=(a-b-c)&255;flags=low|64|(result?0:128)|((a&15)<(b&15)+c?32:0)|(a<b+c?16:0);
        if(gb->cpu_reg.a!=result||gb->cpu_reg.f.reg!=flags){
            alu_failure_detail[0]=gb->cpu_reg.a;alu_failure_detail[1]=gb->cpu_reg.f.reg;
            alu_failure_detail[2]=result;alu_failure_detail[3]=flags;
            alu_failure_detail[4]=a;alu_failure_detail[5]=b;
            return 0x2000000|(a<<16)|(b<<8)|c;
        }
        gb->cpu_reg.a=(uint8_t)a;gb->cpu_reg.f.reg=(uint8_t)f;
        PGB_INSTR_CP_R8(b);
        result=(a-b)&255;flags=low|64|(result?0:128)|((a&15)<(b&15)?32:0)|(a<b?16:0);
        if(gb->cpu_reg.a!=a||gb->cpu_reg.f.reg!=flags)return 0x3000000|(a<<16)|(b<<8)|c;
    }
    for(a=0;a<256;a++)for(f=0;f<256;f++){
        gb->cpu_reg.f.reg=(uint8_t)f;value=(uint8_t)a;PGB_INSTR_INC_R8(value);
        result=(a+1)&255;flags=(f&31)|(result?0:128)|((a&15)==15?32:0);
        if(value!=result||gb->cpu_reg.f.reg!=flags)return 0x4000000|(a<<8)|f;
        gb->cpu_reg.f.reg=(uint8_t)f;value=(uint8_t)a;PGB_INSTR_DEC_R8(value);
        result=(a-1)&255;flags=(f&31)|64|(result?0:128)|((a&15)==0?32:0);
        if(value!=result||gb->cpu_reg.f.reg!=flags)return 0x5000000|(a<<8)|f;
    }
    return 0;
}
