#include "cpu_common.h"


/* 每个阶段通过 CPU 结构体中的暂存值传递数据。请补全以下六个阶段。 */
void fetch(CPU *cpu) //读 pc，memory；写icode, ifun, rA, rB, valC，valP
{
    cpu->rA = RNONE;
    cpu->rB = RNONE;//每次取指前先重置ra和rb

    uint64_t byte0 = read_mem(cpu, cpu->pc, 1);
    if (cpu->stat != AOK) return;
    cpu->icode = (int)(byte0 >> 4);
    cpu->ifun = (int)(byte0 & 15);

    //判断 icode 是否非法

    if (cpu->icode < 0 || cpu->icode > I_POPQ) {
        cpu->stat = INS;
        return;
    }

    if (cpu->icode == I_HALT) {
        cpu->stat = HLT;
        return;
    }
    static const unsigned char instr_format[12][2] = {
    
        [I_HALT]   = {0, 0},
        [I_NOP]    = {0, 0},
        [I_RRMOVQ] = {1, 0},   
        [I_IRMOVQ] = {1, 1},
        [I_RMMOVQ] = {1, 1},
        [I_MRMOVQ] = {1, 1},
        [I_ALU]    = {1, 0},
        [I_JMP]    = {0, 1},
        [I_CALL]   = {0, 1},
        [I_RET]    = {0, 0},
        [I_PUSHQ]  = {1, 0},
        [I_POPQ]   = {1, 0},
};

    int need_regids = instr_format[cpu->icode][0];
    int need_valC = instr_format[cpu->icode][1];

    if (need_regids) {
        uint64_t byte1 = read_mem(cpu, cpu->pc + 1, 1);
        if (cpu->stat != AOK) return;    
        cpu->rA = (int)(byte1 >> 4);
        cpu->rB = (int)(byte1 & 15);   
    }

    if (need_valC) {
        cpu->valC = read_mem(cpu, cpu->pc + 1 + need_regids, 8);
        if (cpu->stat != AOK) return;      
    }   
    
    cpu->valP = cpu->pc + 1 + need_regids + need_valC * 8;
}

void decode(CPU *cpu) //读icode，rA，rB，修改valA和valB
{
    /* TODO: 根据指令选择源寄存器，将读取的值写入 valA 和 valB。
       栈操作隐式使用 RSP，RNONE 对应的值为 0。 */
    cpu->valA = 0;
    cpu->valB = 0;
        switch (cpu->icode) {
            case I_ALU: case I_RMMOVQ:
                cpu->valA = cpu->reg[cpu->rA];
                cpu->valB = cpu->reg[cpu->rB];
                break;
            case I_RRMOVQ:
                cpu->valA = cpu->reg[cpu->rA];
                break;
            case I_MRMOVQ:
                cpu->valB = cpu->reg[cpu->rB];
                break;
            case I_PUSHQ:
                cpu->valA = cpu->reg[cpu->rA];
                cpu->valB = cpu->reg[RSP];
                break;
            case I_POPQ: case I_RET:
                cpu->valA = cpu->reg[RSP];
                cpu->valB = cpu->reg[RSP];
                break;
            case I_CALL:
                cpu->valB = cpu->reg[RSP];
                break;
            default:
                break;                             
        }   
}

void execute(CPU *cpu) //读 icode ifun valA valB valC；写 valE cnd zf sf of
{
    /* TODO: 选择 ALU 操作数并计算 valE。OPq 更新 ZF、SF、OF。
       条件传送和跳转使用 check_cond 计算 cnd。使用无符号运算实现 64 位回绕。 */
    
    switch (cpu->icode) {

        case I_RRMOVQ://包括CXXMOVE的情况
            cpu->valE = cpu->valA;
            cpu->cnd = check_cond(cpu, cpu->ifun);  
            break;

        case I_IRMOVQ:
            cpu->valE = cpu->valC;
            break;

        case I_RMMOVQ: case I_MRMOVQ:
            cpu->valE = cpu->valB + cpu->valC;
            break;
        
        case I_ALU:

            switch (cpu->ifun) {

                case 0://add
                    cpu->valE = cpu->valB + cpu->valA; //溢出情况：a 和 e 异号且 b 和 e 最异号
                    cpu->of = (int)(((cpu->valA ^ cpu->valE) & (cpu->valB ^ cpu->valE)) >> 63);
                    break;

                case 1://sub
                    cpu->valE = cpu->valB - cpu->valA;//溢出情况：a 和 b 异号且 b 和 e 异号
                    cpu->of = (int)(((cpu->valA ^ cpu->valB) & (cpu->valB ^ cpu->valE)) >> 63);
                    break;

                case 2://and
                    cpu->valE = cpu->valB & cpu->valA;
                    cpu->of = 0;
                    break;

                case 3://xor
                    cpu->valE = cpu->valB ^ cpu->valA;
                    cpu->of = 0;
                    break;

                default:
                    cpu->stat = INS;
                    return;
            }
            cpu->zf = (cpu->valE == 0);
            cpu->sf = (int)(cpu->valE >> 63);
            break;

        case I_JMP:
            cpu->cnd = check_cond(cpu, cpu->ifun);
            break;
            
        case I_CALL: case I_PUSHQ:
            cpu->valE = cpu->valB - 8;
            break;

        case I_RET: case I_POPQ:
            cpu->valE = cpu->valB + 8;
            break;
        
        default: break;
        
    }

}

void memory_stage(CPU *cpu)
{
    /* TODO: 根据指令访问内存。pushq 写入 valA，call 写入 valP。
       读取操作将结果写入 valM，使用 read_mem 和 write_mem 检查地址。 */
    cpu->valM = 0;
    //valA 是64字节，要拆成成八字节
       switch(cpu->icode) {

        case I_RMMOVQ: case I_PUSHQ:
            write_mem(cpu, cpu->valE, 8, cpu->valA);//非法的内存写入已经在write_mem部分被拦截
            break;

        case I_CALL:
            write_mem(cpu, cpu->valE, 8, cpu->valP);
            break;       

        case I_RET: case I_POPQ:
            cpu->valM = read_mem(cpu, cpu->valA, 8);
            break;

        case I_MRMOVQ:
            cpu->valM = read_mem(cpu, cpu->valE, 8);
            break;
        
        default: break;

    }
       
}

void write_back(CPU *cpu)
{
    /* TODO: 选择 dstE、dstM 并写入寄存器。
       若两者均为 RSP，valM 应覆盖 valE。 */
    switch (cpu->icode) {

        case I_ALU: case I_IRMOVQ:
            cpu->reg[cpu->rB] = cpu->valE;
            break;

        case I_RRMOVQ:
            if (cpu->cnd == 1) cpu->reg[cpu->rB] = cpu->valE;
            break; 

        case I_MRMOVQ:
            cpu->reg[cpu->rA] = cpu->valM;
            break; 

        case I_PUSHQ: case I_CALL: case I_RET:
            cpu->reg[RSP] = cpu->valE;
            break;

        case I_POPQ:
            cpu->reg[RSP] = cpu->valE;
            cpu->reg[cpu->rA] = cpu->valM;
            break;

        default:
            break;

    }
}

void update_pc(CPU *cpu)
{
    /* TODO: 按 call、条件跳转、ret 或顺序执行选择下一条指令的地址。 */
    switch(cpu->icode) {

        case I_JMP:
            cpu->pc = cpu->cnd? cpu->valC: cpu->valP;
            break;

        case I_CALL:
            cpu->pc = cpu->valC;
            break;

        case I_RET:
            cpu->pc = cpu->valM;
            break;

        default:
            cpu->pc = cpu->valP;
            break;
    }

}
