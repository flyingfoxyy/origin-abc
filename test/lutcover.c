#ifdef NDEBUG
#undef NDEBUG
#endif

#include "base/main/mainInt.h"
#include "base/cmd/cmd.h"
#include "aig/gia/gia.h"

ABC_NAMESPACE_USING_NAMESPACE

static void AddLut( Gia_Man_t * p, int Lit, int * Fans, int nFans )
{
    int i, Id = Abc_Lit2Var(Lit);
    Vec_IntWriteEntry(p->vMapping, Id, Vec_IntSize(p->vMapping));
    Vec_IntPush(p->vMapping, nFans);
    for ( i = 0; i < nFans; i++ ) Vec_IntPush(p->vMapping, Abc_Lit2Var(Fans[i]));
    Vec_IntPush(p->vMapping, Id);
}

static Gia_Man_t * Example( int fProtected )
{
    Gia_Man_t * p = Gia_ManStart(32);
    int a = Gia_ManAppendCi(p), b = Gia_ManAppendCi(p);
    int c = Gia_ManAppendCi(p), d = Gia_ManAppendCi(p);
    int x = Gia_ManAppendAnd(p, a, b), y = Gia_ManAppendAnd(p, c, d);
    int t = Gia_ManAppendAnd(p, x, y);
    int r = Gia_ManAppendAnd(p, a, Abc_LitNot(t));
    int s = Gia_ManAppendAnd(p, b, Abc_LitNot(t));
    int Fans[3];
    Gia_ManAppendCo(p, r);
    Gia_ManAppendCo(p, s);
    if ( fProtected ) Gia_ManAppendCo(p, x);
    p->pName = Abc_UtilStrsav("joint_cover");
    p->vMapping = Vec_IntStart(Gia_ManObjNum(p));
    Fans[0] = a; Fans[1] = b; AddLut(p, x, Fans, 2);
    Fans[0] = c; Fans[1] = d; Fans[2] = x; AddLut(p, t, Fans, 3);
    Fans[0] = a; Fans[1] = t; AddLut(p, r, Fans, 2);
    Fans[0] = b; Fans[1] = t; AddLut(p, s, Fans, 2);
    return p;
}

static unsigned Evaluate( Gia_Man_t * p, int Pattern )
{
    Vec_Int_t * Values = Vec_IntStart(Gia_ManObjNum(p));
    Gia_Obj_t * Obj;
    unsigned Result = 0;
    int i, Id, k;
    Gia_ManForEachCi(p, Obj, i)
        Vec_IntWriteEntry(Values, Gia_ObjId(p, Obj), (Pattern >> i) & 1);
    Gia_ObjComputeTruthTableStart(p, 6);
    Gia_ManForEachLut(p, Id)
    {
        Vec_Int_t * Leaves = Vec_IntAlloc(6);
        word Truth;
        int Index = 0;
        Gia_LutForEachFanin(p, Id, i, k)
        {
            Vec_IntPush(Leaves, i);
            Index |= Vec_IntEntry(Values, i) << k;
        }
        Truth = *Gia_ObjComputeTruthTableCut(p, Gia_ManObj(p, Id), Leaves);
        Vec_IntWriteEntry(Values, Id, (int)((Truth >> Index) & 1));
        Vec_IntFree(Leaves);
    }
    Gia_ObjComputeTruthTableStop(p);
    Gia_ManForEachCo(p, Obj, i)
        Result |= (unsigned)(Vec_IntEntry(Values, Gia_ObjFaninId0p(p, Obj)) ^ Gia_ObjFaninC0(Obj)) << i;
    Vec_IntFree(Values);
    return Result;
}

static void CheckExample( int fProtected, int nRoots, int ExpectedArea )
{
    Abc_Frame_t * Frame = Abc_FrameGetGlobalFrame();
    Gia_Man_t * p = Example(fProtected);
    Vec_Int_t * Mapping;
    unsigned Expected[16];
    char Command[80];
    int i, OldDepth = Gia_ManLutLevel(p, NULL), OldObjects = Gia_ManObjNum(p);
    for ( i = 0; i < 16; i++ ) Expected[i] = Evaluate(p, i);
    Abc_FrameUpdateGia(Frame, p);
    sprintf(Command, "&lutcover -K 3 -N %d -R 2 -v", nRoots);
    assert(Cmd_CommandExecute(Frame, Command) == 0);
    p = Frame->pGia;
    assert(Gia_ManObjNum(p) == OldObjects);
    assert(Gia_ManLutNum(p) == ExpectedArea);
    assert(Gia_ManLutLevel(p, NULL) <= OldDepth);
    Gia_ManMappingVerify(p);
    for ( i = 0; i < 16; i++ ) assert(Evaluate(p, i) == Expected[i]);
    Mapping = Vec_IntDup(p->vMapping);
    assert(Cmd_CommandExecute(Frame, Command) == 0);
    assert(Vec_IntSize(Mapping) == Vec_IntSize(Frame->pGia->vMapping));
    assert(!memcmp(Vec_IntArray(Mapping), Vec_IntArray(Frame->pGia->vMapping), sizeof(int)*Vec_IntSize(Mapping)));
    Vec_IntFree(Mapping);
}

static unsigned Simulate( Gia_Man_t * p, int Pattern )
{
    Vec_Int_t * Values = Vec_IntStart(Gia_ManObjNum(p));
    Gia_Obj_t * Obj;
    unsigned Result = 0;
    int i;
    Gia_ManForEachCi(p, Obj, i)
        Vec_IntWriteEntry(Values, Gia_ObjId(p, Obj), (Pattern >> i) & 1);
    Gia_ManForEachAnd(p, Obj, i)
        Vec_IntWriteEntry(Values, i,
            (Vec_IntEntry(Values, Gia_ObjFaninId0(Obj, i)) ^ Gia_ObjFaninC0(Obj)) &
            (Vec_IntEntry(Values, Gia_ObjFaninId1(Obj, i)) ^ Gia_ObjFaninC1(Obj)));
    Gia_ManForEachCo(p, Obj, i)
        Result |= (unsigned)(Vec_IntEntry(Values, Gia_ObjFaninId0p(p, Obj)) ^ Gia_ObjFaninC0(Obj)) << i;
    Vec_IntFree(Values);
    return Result;
}

static void CheckRandom( void )
{
    Abc_Frame_t * Frame = Abc_FrameGetGlobalFrame();
    unsigned Seed = 923;
    int Test, i, j;
    for ( Test = 0; Test < 80; Test++ )
    {
        Gia_Man_t * p = Gia_ManStart(128);
        unsigned Expected[32];
        int Fans[2], Initial, Depth, Removed;
        for ( i = 0; i < 5; i++ ) Gia_ManAppendCi(p);
        for ( i = 0; i < 24; i++ )
        {
            for ( j = 0; j < 2; j++ )
            {
                Seed = 1664525u*Seed+1013904223u;
                Fans[j] = 2*(1+(int)((Seed >> 4) % (Gia_ManObjNum(p)-1))) + (int)(Seed & 1);
            }
            if ( Abc_Lit2Var(Fans[0]) == Abc_Lit2Var(Fans[1]) )
                Fans[1] = 2*(Abc_Lit2Var(Fans[1]) % (Gia_ManObjNum(p)-1)+1) + (Fans[1] & 1);
            Gia_ManAppendAnd(p, Fans[0], Fans[1]);
        }
        for ( i = 0; i < 4; i++ ) Gia_ManAppendCo(p, 2*(29-i));
        p->pName = Abc_UtilStrsav("random_cover");
        p->vMapping = Vec_IntStart(Gia_ManObjNum(p));
        for ( i = 6; i < 30; i++ )
        {
            Gia_Obj_t * Obj = Gia_ManObj(p, i);
            Fans[0] = 2*Gia_ObjFaninId0(Obj, i);
            Fans[1] = 2*Gia_ObjFaninId1(Obj, i);
            AddLut(p, 2*i, Fans, 2);
        }
        Initial = Gia_ManLutNum(p);
        Depth = Gia_ManLutLevel(p, NULL);
        for ( i = 0; i < 32; i++ ) Expected[i] = Simulate(p, i);
        Abc_FrameUpdateGia(Frame, p);
        Removed = Gia_ManLutCover(p, 3, 8, 4, 2, 0);
        assert(Removed >= 0 && Removed == Initial-Gia_ManLutNum(p));
        p = Frame->pGia;
        assert(Gia_ManLutNum(p) <= Initial);
        assert(Gia_ManLutLevel(p, NULL) <= Depth);
        for ( i = 0; i < 32; i++ ) assert(Evaluate(p, i) == Expected[i]);
    }
}

static void CheckConstant( void )
{
    Abc_Frame_t * Frame = Abc_FrameGetGlobalFrame();
    Gia_Man_t * p = Gia_ManStart(32);
    int a = Gia_ManAppendCi(p), b = Gia_ManAppendCi(p);
    int c = Gia_ManAppendCi(p), d = Gia_ManAppendCi(p);
    int x = Gia_ManAppendAnd(p, a, b), y = Gia_ManAppendAnd(p, c, d);
    int z = Gia_ManAppendAnd(p, y, 1), t = Gia_ManAppendAnd(p, x, z);
    int r = Gia_ManAppendAnd(p, a, Abc_LitNot(t));
    int s = Gia_ManAppendAnd(p, b, Abc_LitNot(t));
    int Fans[3], i, Depth;
    unsigned Expected[16];
    Gia_ManAppendCo(p, r);
    Gia_ManAppendCo(p, s);
    Gia_ManAppendCo(p, x);
    p->pName = Abc_UtilStrsav("constant_cover");
    p->vMapping = Vec_IntStart(Gia_ManObjNum(p));
    Fans[0] = a; Fans[1] = b; AddLut(p, x, Fans, 2);
    Fans[0] = c; Fans[1] = d; Fans[2] = 0; AddLut(p, z, Fans, 3);
    Fans[0] = x; Fans[1] = z; AddLut(p, t, Fans, 2);
    Fans[0] = a; Fans[1] = t; AddLut(p, r, Fans, 2);
    Fans[0] = b; Fans[1] = t; AddLut(p, s, Fans, 2);
    Depth = Gia_ManLutLevel(p, NULL);
    for ( i = 0; i < 16; i++ ) Expected[i] = Simulate(p, i);
    Abc_FrameUpdateGia(Frame, p);
    assert(Cmd_CommandExecute(Frame, "&put") == 0);
    assert(Gia_ManLutCover(p, 3, 8, 2, 2, 0) == 1);
    assert(Gia_ManLutNum(p) == 4);
    assert(Gia_ManLutLevel(p, NULL) <= Depth);
    for ( i = 0; i < 16; i++ ) assert(Evaluate(p, i) == Expected[i]);
    assert(Cmd_CommandExecute(Frame, "&put") == 0);
}

static void CheckRejected( void )
{
    Abc_Frame_t * Frame = Abc_FrameGetGlobalFrame();
    Gia_Man_t * p = Example(0);
    Vec_Int_t * Mapping = Vec_IntDup(p->vMapping);
    char * Commands[] = { "&lutcover -K 2", "&lutcover -C 0", "&lutcover -N 5", "&lutcover -R -1", "&lutcover -N 2junk", "&lutcover extra" };
    int i;
    Abc_FrameUpdateGia(Frame, p);
    for ( i = 0; i < (int)(sizeof(Commands)/sizeof(Commands[0])); i++ )
    {
        assert(Cmd_CommandExecute(Frame, Commands[i]) != 0);
        assert(Frame->pGia == p);
        assert(Vec_IntSize(Mapping) == Vec_IntSize(p->vMapping));
        assert(!memcmp(Vec_IntArray(Mapping), Vec_IntArray(p->vMapping), sizeof(int)*Vec_IntSize(Mapping)));
    }
    Vec_IntFree(Mapping);
}

int main( int argc, char ** argv )
{
    Abc_Start();
    CheckExample(0, 1, 4);
    CheckExample(0, 2, 3);
    CheckExample(1, 2, 4);
    CheckRandom();
    CheckConstant();
    CheckRejected();
    Abc_Stop();
    puts("PASS: joint cover, shared costs, output protection, equivalence, and repeatability");
    return 0;
}
