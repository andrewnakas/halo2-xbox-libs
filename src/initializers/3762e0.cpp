// Start-up and exit code of file-scope objects and constants, one function each as the compiler emits them: constants that
// headers define in every source file, constructor calls with their exit registrations, destructor calls.
// Written by tools/gen_init.py from the retail code.
// @flags /O2 /arch:SSE
extern "C" int __cdecl atexit(void (__cdecl *function)());

struct s_object
{
	void function_2d6fc0(long, long);
	void function_2d9750(long, long, long, long, long, long, long, long);
	void function_301a50();
	void function_315510();
	void function_3155d0();
	void function_3156c0();
	void function_315700();
	void function_318970();
	void function_3192b0();
	void function_3192c0();
	void function_31c000();
	void function_3202df();
	void function_32ae90(long, long);
	void function_32b070();
	void function_32ed60();
};

extern float data_5234c8;
extern float data_5234cc;
extern float data_5234d0;
extern float data_5234d4;
extern float data_5234d8;
extern float data_5234dc;
extern float data_5234e0;
extern float data_5234e4;
extern float data_525908;
extern float data_52590c;
extern float data_525910;
extern float data_525914;
extern float data_525918;
extern float data_52591c;
extern float data_525920;
extern float data_525924;
extern float data_525928;
extern float data_52592c;
extern float data_525930;
extern float data_525934;
extern float data_525938;
extern float data_52593c;
extern float data_525940;
extern float data_525944;
extern float data_525948;
extern float data_52594c;
extern float data_525950;
extern float data_525954;
extern float data_525958;
extern float data_52595c;
extern float data_525960;
extern float data_525964;
extern float data_525968;
extern float data_52596c;
extern float data_525970;
extern float data_525974;
extern float data_525978;
extern float data_52597c;
extern float data_525980;
extern float data_525984;
extern float data_525988;
extern float data_5259a4;
extern float data_5259a8;
extern float data_5259ac;
extern float data_5259b0;
extern float data_5259b4;
extern float data_547628;
extern float data_54762c;
extern float data_547630;
extern float data_547634;
extern float data_547638;
extern float data_54763c;
extern float data_547640;
extern float data_547644;
extern float data_547648;
extern float data_54764c;
extern float data_547650;
extern float data_547654;
extern float data_547658;
extern float data_5476b8;
extern float data_5476bc;
extern float data_5476c0;
extern float data_5476c4;
extern float data_5476c8;
extern float data_5476cc;
extern float data_5476d0;
extern float data_5476d4;
extern float data_5476d8;
extern float data_5476dc;
extern float data_5476e0;
extern float data_5476e4;
extern float data_5476e8;
extern float data_5476ec;
extern float data_5476f0;
extern float data_547f08;
extern float data_547f0c;
extern float data_547f10;
extern float data_547f14;
extern float data_547f18;
extern float data_547f1c;
extern float data_547f20;
extern float data_547f7c;
extern float data_547f80;
extern float data_54d548;
extern float data_54d54c;
extern float data_54d550;
extern float data_54d554;
extern float data_54d558;
extern float data_54d55c;
extern float data_54d560;
extern float data_54d564;
extern float data_54d568;
extern float data_54d56c;
extern float data_54d58c;
extern float data_54d590;
extern float data_54d594;
extern float data_54e800;
extern float data_54e804;
extern float data_54e808;
extern float data_54e80c;
extern float data_54e810;
extern float data_54e814;
extern float data_54e818;
extern float data_54e81c;
extern float data_54e820;
extern float data_54e824;
extern float data_54e828;
extern float data_54e82c;
extern float data_54e830;
extern float data_54e834;
extern float data_54e838;
extern float data_54e83c;
extern float data_54e840;
extern float data_54e844;
extern float data_54e848;
extern float data_54e84c;
extern float data_54e850;
extern float data_54e854;
extern float data_54e858;
extern float data_54e85c;
extern float data_54e860;
extern float data_54e864;
extern float data_54e868;
extern float data_54e86c;
extern float data_54e870;
extern float data_54e874;
extern float data_54e878;
extern float data_54e87c;
extern float data_54e880;
extern float data_54e884;
extern float data_54e888;
extern float data_54e88c;
extern float data_54e890;
extern float data_54e894;
extern float data_54e89c;
extern float data_557c28;
extern float data_557c2c;
extern float data_557c30;
extern float data_557c34;
extern float data_557c38;
extern float data_557c3c;
extern float data_557c54;
extern float data_557c58;
extern float data_557c5c;
extern float data_557c60;
extern float data_557c64;
extern float data_557c68;
extern float data_557c70;
extern float data_55c284;
extern float data_55c288;
extern float data_55c28c;
extern float data_55c290;
extern float data_55c294;
extern float data_55c298;
extern float data_55c29c;
extern float data_55c2a0;
extern float data_55c2a4;
extern float data_55c2a8;
extern float data_55c2ac;
extern float data_55c2b0;
extern float data_55c2b4;
extern float data_55c2b8;
extern float data_55c2bc;
extern float data_55c2c0;
extern float data_55c2c4;
extern float data_55c2c8;
extern float data_55c2cc;
extern float data_55c2d4;
extern float data_55c2d8;
extern float data_55c2dc;
extern float data_55e470;
extern float data_55e474;
extern float data_55e478;
extern float data_55e47c;
extern float data_55e480;
extern float data_55e484;
extern float data_55e488;
extern float data_55e48c;
extern float data_55e490;
extern float data_55e494;
extern float data_55e498;
extern float data_55e49c;
extern float data_55e4a0;
extern float data_55e4a4;
extern float data_55e4a8;
extern float data_55e4ac;
extern float data_55e4b0;
extern float data_55e4b4;
extern float data_55e4b8;
extern float data_55e4bc;
extern float data_55e4c0;
extern float data_55e4c4;
extern float data_55e4c8;
extern float data_55e4cc;
extern float data_55e5b0;
extern float data_55e5b4;
extern float data_55e5b8;
extern float data_55e5bc;
extern float data_55e5c0;
extern float data_55e5c4;
extern float data_55e5c8;
extern float data_55e5cc;
extern float data_55e5d0;
extern float data_55e5d4;
extern float data_55e5d8;
extern float data_55e5dc;
extern float data_55e5e0;
extern float data_55e5e4;
extern float data_55e5e8;
extern float data_55e5ec;
extern float data_55e5f0;
extern float data_55e5f4;
extern float data_55e5f8;
extern float data_55e5fc;
extern float data_55e600;
extern float data_55e604;
extern float data_55e60c;
extern float data_55e610;
extern float data_55e614;
extern float data_55e618;
extern float data_55e61c;
extern float data_55e620;
extern long data_411ec8;
extern long data_411f28;
extern long data_411fa8;
extern long data_412090;
extern long data_4120a0;
extern long data_412338;
extern long data_412368;
extern long data_4123b8;
extern long data_412438;
extern long data_412450;
extern long data_412460;
extern long data_412474;
extern long data_412490;
extern long data_4124b0;
extern long data_4124d0;
extern long data_4124f8;
extern long data_412508;
extern long data_412520;
extern long data_412530;
extern long data_412550;
extern long data_412574;
extern long data_413070;
extern long data_413090;
extern long data_4130d4;
extern long data_4130e4;
extern long data_413168;
extern long data_413178;
extern long data_4131a8;
extern long data_4131bc;
extern long data_4131dc;
extern long data_4131ec;
extern long data_4131fc;
extern long data_41321c;
extern long data_413234;
extern long data_413264;
extern long data_413284;
extern long data_413294;
extern long data_4132b4;
extern long data_4132e8;
extern long data_413304;
extern long data_413324;
extern long data_413360;
extern long data_41336c;
extern long data_413384;
extern long data_413394;
extern long data_4133ac;
extern long data_4133c0;
extern long data_4133e0;
extern long data_41340c;
extern long data_413418;
extern long data_413428;
extern long data_41344c;
extern long data_413564;
extern long data_4137f4;
extern long data_41380c;
extern long data_413a58;
extern long data_413bf8;
extern long data_413fa4;
extern long data_414038;
extern long data_414108;
extern long data_414304;
extern long data_4144a4;
extern long data_4144c4;
extern long data_4144e4;
extern long data_414538;
extern long data_4145f8;
extern long data_4146d0;
extern long data_414728;
extern long data_4147c8;
extern long data_414840;
extern long data_414890;
extern long data_4148e0;
extern long data_4148f8;
extern long data_414938;
extern long data_414958;
extern long data_414970;
extern long data_4149b8;
extern long data_414a08;
extern long data_414a98;
extern long data_414adc;
extern long data_414b0c;
extern long data_414b34;
extern long data_414b78;
extern long data_414c08;
extern long data_414c8c;
extern long data_414d64;
extern long data_414d88;
extern long data_414e6c;
extern long data_414e78;
extern long data_414e88;
extern long data_414e94;
extern long data_414ea4;
extern long data_414ee8;
extern long data_414fa8;
extern long data_415094;
extern long data_4150a4;
extern long data_4150b0;
extern long data_4150f0;
extern long data_41532c;
extern long data_41538c;
extern long data_4153a4;
extern long data_415404;
extern long data_41541c;
extern long data_41661c;
extern long data_417370;
extern long data_4173e4;
extern long data_41745c;
extern long data_4174d0;
extern long data_43e544;
extern long data_43e55c;
extern long data_450fa0;
extern long data_451058;
extern long data_451188;
extern long data_451240;
extern long data_451318;
extern long data_451410;
extern long data_4514e8;
extern long data_4516a8;
extern long data_4517a8;
extern long data_451b18;
extern long data_451f68;
extern long data_452030;
extern long data_4520f0;
extern long data_452210;
extern long data_452788;
extern long data_452848;
extern long data_453760;
extern long data_461de0;
extern long data_461de4;
extern long data_461de8;
extern long data_461df8;
extern long data_461dfc;
extern long data_461e04;
extern long data_461e08;
extern long data_461e7c;
extern long data_461e80;
extern long data_461ee0;
extern long data_461ee4;
extern long data_461f30;
extern long data_461f34;
extern long data_461f3c;
extern long data_461f40;
extern long data_462cbc;
extern long data_466dd8;
extern long data_466ddc;
extern long data_466de4;
extern long data_466de8;
extern long data_466df0;
extern long data_466df4;
extern long data_467128;
extern long data_46f38c;
extern long data_46f3a4;
extern long data_46f3a8;
extern long data_46f3ac;
extern long data_46f3b0;
extern long data_46f3b4;
extern long data_46f3b8;
extern long data_46f3bc;
extern long data_46f3c0;
extern long data_46f3c4;
extern long data_46f3c8;
extern long data_46f3cc;
extern long data_46f3d0;
extern long data_46f3d4;
extern long data_46f428;
extern long data_46f42c;
extern long data_46f430;
extern long data_46f434;
extern long data_46f438;
extern long data_46f65c;
extern long data_46f660;
extern long data_46f664;
extern long data_46f668;
extern long data_46f66c;
extern long data_46f6d4;
extern long data_46f6d8;
extern long data_46f6dc;
extern long data_46f6e0;
extern long data_46f70c;
extern long data_46f74c;
extern long data_46f750;
extern long data_46f7d0;
extern long data_46f7d4;
extern long data_46f7d8;
extern long data_46f7dc;
extern long data_46f7e0;
extern long data_46f7e4;
extern long data_46f7e8;
extern long data_46f840;
extern long data_46fab4;
extern long data_46fab8;
extern long data_46fabc;
extern long data_46fac0;
extern long data_46fac4;
extern long data_46fac8;
extern long data_46facc;
extern long data_46fad0;
extern long data_46fb78;
extern long data_46fb7c;
extern long data_46fb80;
extern long data_46fb84;
extern long data_46fb88;
extern long data_46fb8c;
extern long data_46fb90;
extern long data_46fb94;
extern long data_46fb98;
extern long data_46fb9c;
extern long data_46fba0;
extern long data_46fba4;
extern long data_46fbbc;
extern long data_46fbc0;
extern long data_46fbc4;
extern long data_46fbc8;
extern long data_46fbcc;
extern long data_46fbd0;
extern long data_46fbd4;
extern long data_46fbd8;
extern long data_46fbe0;
extern long data_470b48;
extern long data_470b54;
extern long data_470b60;
extern long data_470b64;
extern long data_470b68;
extern long data_470b6c;
extern long data_470c54;
extern long data_476f5c;
extern long data_4797b0;
extern long data_4797b4;
extern long data_4797b8;
extern long data_4797bc;
extern long data_4797c0;
extern long data_4797c4;
extern long data_4797c8;
extern long data_4797cc;
extern long data_4797dc;
extern long data_4797e0;
extern long data_47980c;
extern long data_479810;
extern long data_479814;
extern long data_479818;
extern long data_47982c;
extern long data_479848;
extern long data_47984c;
extern long data_4798b0;
extern long data_4798d0;
extern long data_47d934;
extern long data_47d984;
extern long data_47d9d0;
extern long data_47d9e4;
extern long data_47da34;
extern long data_47daac;
extern long data_47dafc;
extern long data_47db4c;
extern long data_47db9c;
extern long data_47dbec;
extern long data_47dc3c;
extern long data_47dc8c;
extern long data_47dcd8;
extern long data_47dcec;
extern long data_47dd04;
extern long data_47dd74;
extern long data_47ddd4;
extern long data_47dde8;
extern long data_47ddfc;
extern long data_47de10;
extern long data_47de24;
extern long data_47de74;
extern long data_47dec4;
extern long data_47df14;
extern long data_47df64;
extern long data_47e034;
extern long data_47e084;
extern long data_47e214;
extern long data_47e264;
extern long data_47e304;
extern long data_47e354;
extern long data_47e3a0;
extern long data_47e3b4;
extern long data_47e3cc;
extern long data_47e430;
extern long data_47e458;
extern long data_47e46c;
extern long data_47e480;
extern long data_47e494;
extern long data_47e4d0;
extern long data_47e4fc;
extern long data_47e5ac;
extern long data_47e5fc;
extern long data_47e64c;
extern long data_47e6bc;
extern long data_47e730;
extern long data_47e758;
extern long data_47e76c;
extern long data_47e794;
extern long data_47e7ac;
extern long data_47e7fc;
extern long data_47e84c;
extern long data_47e89c;
extern long data_47e90c;
extern long data_47e980;
extern long data_47e994;
extern long data_47e9a8;
extern long data_47e9bc;
extern long data_47e9d4;
extern long data_47ea40;
extern long data_47ea54;
extern long data_47eb0c;
extern long data_47ebfc;
extern long data_47ec4c;
extern long data_47ecbc;
extern long data_47ed0c;
extern long data_47ed5c;
extern long data_47edac;
extern long data_47ee6c;
extern long data_47eebc;
extern long data_47efac;
extern long data_47f7e0;
extern long data_47f7f4;
extern long data_47f85c;
extern long data_47f8ac;
extern long data_47f8fc;
extern long data_47f948;
extern long data_47faac;
extern long data_480120;
extern long data_480174;
extern long data_480184;
extern long data_4801ac;
extern long data_48027c;
extern long data_4802a8;
extern long data_4802d0;
extern long data_4802f8;
extern long data_480320;
extern long data_480348;
extern long data_480370;
extern long data_48039c;
extern long data_4803c4;
extern long data_4803ec;
extern long data_480414;
extern long data_48043c;
extern long data_480464;
extern long data_48048c;
extern long data_4804b4;
extern long data_4804dc;
extern long data_480504;
extern long data_48052c;
extern long data_480554;
extern long data_48057c;
extern long data_4805a4;
extern long data_4805b8;
extern long data_4805e0;
extern long data_480608;
extern long data_480630;
extern long data_480658;
extern long data_480680;
extern long data_4806a8;
extern long data_4806d0;
extern long data_4806f8;
extern long data_480720;
extern long data_480748;
extern long data_480770;
extern long data_480880;
extern long data_480990;
extern long data_480aa0;
extern long data_480ac8;
extern long data_480af0;
extern long data_480b18;
extern long data_480b40;
extern long data_480b68;
extern long data_480b90;
extern long data_480bb8;
extern long data_480bc0;
extern long data_480be8;
extern long data_480c10;
extern long data_480c38;
extern long data_480c80;
extern long data_480f7c;
extern long data_480f90;
extern long data_484b4c;
extern long data_509438;
extern long data_51f400;
extern long data_52731c;
extern long data_527320;
extern long data_527324;
extern long data_527328;
extern long data_54d570;
extern long data_54e8e0;
extern long data_557c6c;
extern long data_55caf0;
extern long data_55dc30;
extern long data_55e608;
void function_232d54();
void function_232d67();
void function_3762e0();
void function_376300();
void function_376310();
void function_376330();
void function_376350();
void function_376370();
void function_376390();
void function_3763b0();
void function_3763d0();
void function_3763f0();
void function_376410();
void function_376420();
void function_376460();
void function_376480();
void function_3764a0();
void function_3764c0();
void function_3764e0();
void function_3764f0();
void function_376510();
void function_376530();
void function_376550();
void function_376570();
void function_376590();
void function_3765b0();
void function_3765d0();
void function_3765f0();
void function_376610();
void function_376630();
void function_376650();
void function_376670();
void function_376690();
void function_3766b0();
void function_3766d0();
void function_3766f0();
void function_376710();
void function_376730();
void function_376750();
void function_376770();
void function_376790();
void function_3767b0();
void function_3767d0();
void function_376810();
void function_376920();
void function_376940();
void function_376960();
void function_376980();
void function_3769a0();
void function_3769f0();
void function_376ab0();
void function_376ac0();
void function_376ad0();
void function_376ae0();
void function_376af0();
void function_376b00();
void function_376b10();
void function_376b20();
void function_376b30();
void function_376b40();
void function_376b50();
void function_376b60();
void function_376b70();
void function_376b80();
void function_376b90();
void function_376ba0();
void function_376bb0();
void function_376c30();
void function_376c50();
void function_376c70();
void function_376c90();
void function_376cb0();
void function_376cd0();
void function_376cf0();
void function_376d10();
void function_376d30();
void function_376d50();
void function_376d70();
void function_376d90();
void function_376db0();
void function_376ea0();
void function_376ec0();
void function_376ee0();
void function_376f00();
void function_376f50();
void function_376f70();
void function_376f90();
void function_376fb0();
void function_376fd0();
void function_376ff0();
void function_377010();
void function_377030();
void function_377050();
void function_377070();
void function_377090();
void function_3770b0();
void function_3770d0();
void function_3770f0();
void function_377110();
void function_377130();
void function_377140();
void function_377150();
void function_377170();
void function_377190();
void function_3771b0();
void function_3771d0();
void function_3771f0();
void function_377210();
void function_377221();
void function_377232();
void function_377243();
void function_377260();
void function_377270();
void function_377290();
void function_3772b0();
void function_3772d0();
void function_377300();
void function_377320();
void function_377340();
void function_377360();
void function_377380();
void function_3773a0();
void function_3773c0();
void function_3773e0();
void function_377400();
void function_377510();
void function_377530();
void function_377550();
void function_377561();
void function_377572();
void function_377590();
void function_3775b0();
void function_3775d0();
void function_3775f0();
void function_377610();
void function_377630();
void function_377650();
void function_377670();
void function_377690();
void function_3776b0();
void function_3776d0();
void function_3776f0();
void function_377710();
void function_377730();
void function_377750();
void function_377770();
void function_377790();
void function_3777b0();
void function_3777d0();
void function_3777f0();
void function_377810();
void function_377830();
void function_377850();
void function_377870();
void function_377890();
void function_3778d0();
void function_3778f0();
void function_377910();
void function_377930();
void function_377950();
void function_377970();
void function_377990();
void function_3779a0();
void function_3779b0();
void function_3779c0();
void function_3779d0();
void function_3779e0();
void function_3779f0();
void function_377a00();
void function_377a10();
void function_377a20();
void function_377a30();
void function_377a40();
void function_377a50();
void function_377a60();
void function_377a70();
void function_377a80();
void function_377a90();
void function_377aa0();
void function_377ab0();
void function_377ac0();
void function_377ad0();
void function_377ae0();
void function_377af0();
void function_377b00();
void function_377b10();
void function_377b20();
void function_377b30();
void function_377b40();
void function_377b50();
void function_377b60();
void function_377b70();
void function_377b80();
void function_377b90();
void function_377ba0();
void function_377bb0();
void function_377bc0();
void function_377bd0();
void function_377be0();
void function_377bf0();
void function_377c00();
void function_377c10();
void function_377c20();
void function_377c30();
void function_377c40();
void function_377c50();
void function_377c60();
void function_377c70();
void function_377c80();
void function_377c90();
void function_377ca0();
void function_377cb0();
void function_377cc0();
void function_377cd0();
void function_377ce0();
void function_377cf0();
void function_377d00();
void function_377d10();
void function_377d20();
void function_377d30();
void function_377d40();
void function_377d50();
void function_377d60();
void function_377d70();
void function_377d80();
void function_377d90();
void function_377da0();
void function_377db0();
void function_377dc0();
void function_377dd0();
void function_377de0();
void function_377df0();
void function_377e00();
void function_377e20();
void function_377e40();
void function_377e60();
void function_377e80();
void function_377ea0();
void function_377ec0();
void function_377ed0();
void function_377f10();
void function_377f30();
void function_377f50();
void function_377f70();
void function_377f90();
void function_377fb0();
void function_377fd0();
void function_377ff0();
void function_378010();
void function_378030();
void function_378050();
void function_378070();
void function_378090();
void function_3780b0();
void function_3780d0();
void function_3780f0();
void function_378110();
void function_378130();
void function_378150();
void function_378180();
void function_3781a0();
void function_3781c0();
void function_378200();
void function_378220();
void function_378240();
void function_378260();
void function_378280();
void function_3782a0();
void function_3782c0();
void function_3782e0();
void function_378300();
void function_378320();
void function_378340();
void function_378360();
void function_378380();
void function_3783a0();
void function_3783c0();
void function_3783e0();
void function_378400();
void function_378420();
void function_378440();
void function_378460();
void function_378480();
void function_3784a0();
void function_3784c0();
void function_3784e0();
void function_378560();
void function_378570();
void function_378580();
void function_378590();
void function_3785a0();
void function_3785b0();
void function_3785c0();
void function_3785d0();
void function_3785f0();
void function_378620();
void function_378640();
void function_378660();
void function_378680();
void function_3786a0();
void function_3786c0();
void function_3786e0();
void function_378700();
void function_378720();
void function_378740();
void function_378760();
void function_378780();
void function_3787a0();
void function_3787c0();
void function_3787e0();
void function_378800();
void function_378820();
void function_378840();
void function_378860();
void function_378880();
void function_378890();
void function_3788b0();
void function_3788d0();
void function_3788f0();
void function_378910();
void function_378a80();
void function_378aa0();
void function_378ad0();
void function_378af0();
void function_378b10();
void function_378b30();
void function_378b60();
void function_378ba0();
void function_378bc0();
void function_378c00();
void function_378c20();
void function_378c50();
void function_378c80();
void function_378cb0();
void function_378cf0();
void function_378d20();
void function_378d60();
void function_378da0();
void function_378dd0();
void function_378e10();
void function_378e40();
void function_378e80();
void function_378ec0();
void function_378f00();
void function_378f40();
void function_378f70();
void function_378fb0();
void function_378ff0();
void function_379030();
void function_379060();
void function_3790a0();
void function_3790d0();
void function_379110();
void function_379150();
void function_379190();
void function_3791d0();
void function_379210();
void function_379250();
void function_379290();
void function_3792d0();
void function_379310();
void function_379350();
void function_379370();
void function_379390();
void function_3793b0();
void function_3793e0();
void function_379420();
void function_379450();
void function_379480();
void function_3794c0();
void function_3794f0();
void function_379520();
void function_379540();
void function_379570();
void function_3795a0();
void function_3795d0();
void function_379600();
void function_379610();
void function_379630();
void function_379650();
void function_379670();
void function_379690();
void function_3796c0();
void function_3796d0();
void function_3796f0();
void function_379700();
void function_379710();
void function_379730();
void function_379740();
void function_379750();
void function_379760();
void function_379770();
void function_379780();
void function_379790();
void function_3797a0();
void function_3797b0();
void function_3797c0();
void function_3797d0();
void function_3797e0();
void function_3797f0();
void function_379800();
void function_379810();
void function_379820();
void function_379830();
void function_379840();
void function_379850();
void function_379860();
void function_379870();
void function_379880();
void function_3798a0();
void function_3798b0();
void function_3798c0();
void function_3798e0();
void function_3798f0();
void function_379900();
void function_379910();
void function_379920();
void function_379930();
void function_379940();
void function_379950();
void function_379960();
void function_379970();
void function_379980();
void function_379990();
void function_3799a0();
void function_3799b0();
void function_3799c0();
void function_3799d0();
void function_3799e0();
void function_3799f0();
void function_379a00();
void function_379a10();
void function_379a20();
void function_379a30();
void function_379a40();
void function_379a50();
void function_379a60();
void function_379a70();
void function_379a80();
void function_379a90();
void function_379aa0();
void function_379ab0();
void function_379ac0();
void function_379ad0();
void function_379ae0();
void function_379af0();
void function_379b00();
void function_379b10();
void function_379b20();
void function_379b30();
void function_379b40();
void function_379b50();
void function_379b60();
void function_379b70();
void function_379b80();
void function_379b90();
void function_379ba0();
void function_379bb0();
void function_379bc0();
void function_379bd0();
void function_379be0();
void function_379bf0();
void function_379bfa();
void function_379c10();
void function_379c20();
void function_379c30();
void function_379c40();

void function_3762e0()
{
	atexit((void (__cdecl *)())function_3796c0);
}

void function_376300()
{
	atexit((void (__cdecl *)())function_3796d0);
}

void function_376310()
{
	data_5234c8 = 0.00392156886f;
}

void function_376330()
{
	data_5234cc = 4.0f;
}

void function_376350()
{
	data_5234d0 = 0.125f;
}

void function_376370()
{
	data_5234d4 = data_5234cc * 1.41421354f;
}

void function_376390()
{
	data_5234d8 = 40.0f;
}

void function_3763b0()
{
	data_5234dc = 1.22173047f;
}

void function_3763d0()
{
	data_5234e0 = 0.0174532924f;
}

void function_3763f0()
{
	data_5234e4 = 1.91986215f;
}

void function_376410()
{
	atexit((void (__cdecl *)())function_3796f0);
}

void function_376420()
{
	atexit((void (__cdecl *)())function_379700);
}

void function_376460()
{
	data_525908 = 4.0f;
}

void function_376480()
{
	data_52590c = 0.125f;
}

void function_3764a0()
{
	data_525910 = data_525908 * 1.41421354f;
}

void function_3764c0()
{
	data_525914 = 40.0f;
}

void function_3764e0()
{
	data_509438 = 0;
}

void function_3764f0()
{
	data_525918 = 1.22173047f;
}

void function_376510()
{
	data_52591c = 0.0174532924f;
}

void function_376530()
{
	data_525920 = 1.91986215f;
}

void function_376550()
{
	data_525924 = 4.0f;
}

void function_376570()
{
	data_525928 = 0.125f;
}

void function_376590()
{
	data_52592c = data_525924 * 1.41421354f;
}

void function_3765b0()
{
	data_525930 = 40.0f;
}

void function_3765d0()
{
	data_525934 = 1.22173047f;
}

void function_3765f0()
{
	data_525938 = 0.0174532924f;
}

void function_376610()
{
	data_52593c = 1.91986215f;
}

void function_376630()
{
	data_525940 = 4.0f;
}

void function_376650()
{
	data_525944 = 0.125f;
}

void function_376670()
{
	data_525948 = data_525940 * 1.41421354f;
}

void function_376690()
{
	data_52594c = 40.0f;
}

void function_3766b0()
{
	data_525950 = 4.0f;
}

void function_3766d0()
{
	data_525954 = 0.125f;
}

void function_3766f0()
{
	data_525958 = data_525950 * 1.41421354f;
}

void function_376710()
{
	data_52595c = 5.33333349f;
}

void function_376730()
{
	data_525960 = 10.666667f;
}

void function_376750()
{
	data_525964 = 16.0f;
}

void function_376770()
{
	data_525968 = 8.0f;
}

void function_376790()
{
	data_52596c = 16.0f;
}

void function_3767b0()
{
	data_525970 = 24.0f;
}

void function_3767d0()
{
	data_525974 = data_52595c;
	data_525978 = data_525960;
	data_52597c = data_525964;
}

void function_376810()
{
	data_525980 = data_525968;
	data_525984 = data_52596c;
	data_525988 = data_525970;
}

void function_376920()
{
	data_5259a4 = 4.0f;
}

void function_376940()
{
	data_5259a8 = 0.125f;
}

void function_376960()
{
	data_5259ac = data_5259a4 * 1.41421354f;
}

void function_376980()
{
	data_5259b0 = 40.0f;
}

void function_3769a0()
{
	data_5259b4 = 6.28318548f;
}

void function_3769f0()
{
	data_52731c = data_417370;
	data_527320 = data_4173e4;
	data_527324 = data_41745c;
	data_527328 = data_4174d0;
}

void function_376ab0()
{
	atexit((void (__cdecl *)())function_379750);
}

void function_376ac0()
{
	atexit((void (__cdecl *)())function_379760);
}

void function_376ad0()
{
	atexit((void (__cdecl *)())function_379770);
}

void function_376ae0()
{
	atexit((void (__cdecl *)())function_379780);
}

void function_376af0()
{
	atexit((void (__cdecl *)())function_379790);
}

void function_376b00()
{
	atexit((void (__cdecl *)())function_3797a0);
}

void function_376b10()
{
	atexit((void (__cdecl *)())function_3797b0);
}

void function_376b20()
{
	atexit((void (__cdecl *)())function_3797c0);
}

void function_376b30()
{
	atexit((void (__cdecl *)())function_3797d0);
}

void function_376b40()
{
	atexit((void (__cdecl *)())function_3797e0);
}

void function_376b50()
{
	atexit((void (__cdecl *)())function_3797f0);
}

void function_376b60()
{
	atexit((void (__cdecl *)())function_379800);
}

void function_376b70()
{
	atexit((void (__cdecl *)())function_379810);
}

void function_376b80()
{
	atexit((void (__cdecl *)())function_379820);
}

void function_376b90()
{
	atexit((void (__cdecl *)())function_379830);
}

void function_376ba0()
{
	atexit((void (__cdecl *)())function_379840);
}

void function_376bb0()
{
	atexit((void (__cdecl *)())function_379850);
}

void function_376c30()
{
	data_547628 = 1.22173047f;
}

void function_376c50()
{
	data_54762c = 0.0174532924f;
}

void function_376c70()
{
	data_547630 = 1.91986215f;
}

void function_376c90()
{
	data_547638 = 3.14159274f;
}

void function_376cb0()
{
	data_547634 = 6.28318548f;
}

void function_376cd0()
{
	data_54763c = 1.22173047f;
}

void function_376cf0()
{
	data_547640 = 0.0174532924f;
}

void function_376d10()
{
	data_547644 = 1.91986215f;
}

void function_376d30()
{
	data_547648 = 0.0078125f;
}

void function_376d50()
{
	data_54764c = 0.0078125f;
}

void function_376d70()
{
	data_547650 = 1.22173047f;
}

void function_376d90()
{
	data_547654 = 0.0174532924f;
}

void function_376db0()
{
	data_547658 = 1.91986215f;
}

void function_376ea0()
{
	data_5476b8 = 1.22173047f;
}

void function_376ec0()
{
	data_5476bc = 0.0174532924f;
}

void function_376ee0()
{
	data_5476c0 = 1.91986215f;
}

void function_376f00()
{
	data_5476cc = 3.40282347e+38f;
	data_5476d0 = -3.40282347e+38f;
	data_5476d4 = 3.40282347e+38f;
	data_5476d8 = -3.40282347e+38f;
	data_5476dc = 3.40282347e+38f;
	data_5476e0 = -3.40282347e+38f;
}

void function_376f50()
{
	data_5476c8 = 6.28318548f;
}

void function_376f70()
{
	data_5476c4 = 3.14159274f;
}

void function_376f90()
{
	data_5476e4 = 4.0f;
}

void function_376fb0()
{
	data_5476e8 = 0.125f;
}

void function_376fd0()
{
	data_5476ec = data_5476e4 * 1.41421354f;
}

void function_376ff0()
{
	data_5476f0 = 40.0f;
}

void function_377010()
{
	data_547f08 = 1.22173047f;
}

void function_377030()
{
	data_547f0c = 0.0174532924f;
}

void function_377050()
{
	data_547f10 = 1.91986215f;
}

void function_377070()
{
	data_547f14 = 8.96470642f;
}

void function_377090()
{
	data_547f18 = 1.22173047f;
}

void function_3770b0()
{
	data_547f1c = 0.0174532924f;
}

void function_3770d0()
{
	data_547f20 = 1.91986215f;
}

void function_3770f0()
{
	data_547f7c = 0.666666687f;
}

void function_377110()
{
	data_547f80 = 1.0f;
}

void function_377130()
{
	atexit((void (__cdecl *)())function_379860);
}

void function_377140()
{
	atexit((void (__cdecl *)())function_379870);
}

void function_377150()
{
	data_54d548 = 4.0f;
}

void function_377170()
{
	data_54d54c = 0.125f;
}

void function_377190()
{
	data_54d550 = data_54d548 * 1.41421354f;
}

void function_3771b0()
{
	data_54d554 = 40.0f;
}

void function_3771d0()
{
	data_54d558 = 1.22173047f;
}

void function_3771f0()
{
	data_54d55c = 0.0174532924f;
}

void function_377210()
{
	data_54d560 = 1.91986215f;
}

void function_377221()
{
	data_54d564 = 1.22173047f;
}

void function_377232()
{
	data_54d568 = 0.0174532924f;
}

void function_377243()
{
	data_54d56c = 1.91986215f;
}

void function_377260()
{
	atexit((void (__cdecl *)())function_379880);
}

void function_377270()
{
	data_54d594 = 1.57079637f;
}

void function_377290()
{
	data_54d590 = 3.14159274f;
}

void function_3772b0()
{
	data_54d58c = 6.28318548f;
}

void function_3772d0()
{
	((s_object *)&data_4798b0)->function_2d6fc0((long)&data_4798d0, 0x4000);
	atexit((void (__cdecl *)())function_3798a0);
}

void function_377300()
{
	data_54e800 = 1.22173047f;
}

void function_377320()
{
	data_54e804 = 0.0174532924f;
}

void function_377340()
{
	data_54e808 = 1.91986215f;
}

void function_377360()
{
	data_54e80c = 1.22173047f;
}

void function_377380()
{
	data_54e810 = 0.0174532924f;
}

void function_3773a0()
{
	data_54e814 = 1.91986215f;
}

void function_3773c0()
{
	data_54e818 = 1.22173047f;
}

void function_3773e0()
{
	data_54e81c = 0.0174532924f;
}

void function_377400()
{
	data_54e820 = 1.91986215f;
}

void function_377510()
{
	data_54e824 = 1.22173047f;
}

void function_377530()
{
	data_54e828 = 0.0174532924f;
}

void function_377550()
{
	data_54e82c = 1.91986215f;
}

void function_377561()
{
	data_54e834 = 3.14159274f;
}

void function_377572()
{
	data_54e830 = 6.28318548f;
}

void function_377590()
{
	data_54e838 = 1.22173047f;
}

void function_3775b0()
{
	data_54e83c = 0.0174532924f;
}

void function_3775d0()
{
	data_54e840 = 1.91986215f;
}

void function_3775f0()
{
	data_54e844 = 4.0f;
}

void function_377610()
{
	data_54e848 = 0.125f;
}

void function_377630()
{
	data_54e84c = data_54e844 * 1.41421354f;
}

void function_377650()
{
	data_54e850 = 40.0f;
}

void function_377670()
{
	data_54e854 = 1.22173047f;
}

void function_377690()
{
	data_54e858 = 0.0174532924f;
}

void function_3776b0()
{
	data_54e85c = 1.91986215f;
}

void function_3776d0()
{
	data_54e860 = 50000.0f;
}

void function_3776f0()
{
	data_54e864 = 1.22173047f;
}

void function_377710()
{
	data_54e868 = 0.0174532924f;
}

void function_377730()
{
	data_54e86c = 1.91986215f;
}

void function_377750()
{
	data_54e870 = 0.0625f;
}

void function_377770()
{
	data_54e874 = 1.22173047f;
}

void function_377790()
{
	data_54e878 = 0.0174532924f;
}

void function_3777b0()
{
	data_54e87c = 1.91986215f;
}

void function_3777d0()
{
	data_54e880 = 0.261799395f;
}

void function_3777f0()
{
	data_54e888 = 3.14159274f;
}

void function_377810()
{
	data_54e884 = 6.28318548f;
}

void function_377830()
{
	data_54e88c = 1.22173047f;
}

void function_377850()
{
	data_54e890 = 0.0174532924f;
}

void function_377870()
{
	data_54e894 = 1.91986215f;
}

void function_377890()
{
	data_54e89c = 8.96470642f;
}

void function_3778d0()
{
	data_557c28 = 1.22173047f;
}

void function_3778f0()
{
	data_557c2c = 0.0174532924f;
}

void function_377910()
{
	data_557c30 = 1.91986215f;
}

void function_377930()
{
	data_557c34 = 1.22173047f;
}

void function_377950()
{
	data_557c38 = 0.0174532924f;
}

void function_377970()
{
	data_557c3c = 1.91986215f;
}

void function_377990()
{
	data_47d934 = data_46f38c;
}

void function_3779a0()
{
	data_47d984 = data_46f3a4;
}

void function_3779b0()
{
	data_47d9d0 = data_46f3a8;
}

void function_3779c0()
{
	data_47d9e4 = data_46f3ac;
}

void function_3779d0()
{
	data_47da34 = data_46f3b0;
}

void function_3779e0()
{
	data_47daac = data_46f3b4;
}

void function_3779f0()
{
	data_47dafc = data_46f3b8;
}

void function_377a00()
{
	data_47db4c = data_46f3bc;
}

void function_377a10()
{
	data_47db9c = data_46f3c0;
}

void function_377a20()
{
	data_47dbec = data_46f3c4;
}

void function_377a30()
{
	data_47dc3c = data_46f3c4;
}

void function_377a40()
{
	data_47dc8c = data_46f3c8;
}

void function_377a50()
{
	data_47dcd8 = data_46f3cc;
}

void function_377a60()
{
	data_47dcec = data_46f3d0;
}

void function_377a70()
{
	data_47dd04 = data_46f3d4;
}

void function_377a80()
{
	data_47dd74 = data_46f428;
}

void function_377a90()
{
	data_47ddd4 = data_46f42c;
}

void function_377aa0()
{
	data_47dde8 = data_46f430;
}

void function_377ab0()
{
	data_47ddfc = data_46f434;
}

void function_377ac0()
{
	data_47de10 = data_46f438;
}

void function_377ad0()
{
	data_47de24 = data_46f65c;
}

void function_377ae0()
{
	data_47de74 = data_46f660;
}

void function_377af0()
{
	data_47dec4 = data_46f664;
}

void function_377b00()
{
	data_47df14 = data_46f668;
}

void function_377b10()
{
	data_47df64 = data_46f66c;
}

void function_377b20()
{
	data_47e034 = data_46f6d4;
}

void function_377b30()
{
	data_47e084 = data_46f6d8;
}

void function_377b40()
{
	data_47e214 = data_46f6dc;
}

void function_377b50()
{
	data_47e264 = data_46f6e0;
}

void function_377b60()
{
	data_47e304 = data_46f70c;
}

void function_377b70()
{
	data_47e354 = data_46f70c;
}

void function_377b80()
{
	data_47e3a0 = data_46f74c;
}

void function_377b90()
{
	data_47e3b4 = data_46f750;
}

void function_377ba0()
{
	data_47e3cc = data_46f7d0;
}

void function_377bb0()
{
	data_47e430 = data_46f7d4;
}

void function_377bc0()
{
	data_47e458 = data_46f7d8;
}

void function_377bd0()
{
	data_47e46c = data_46f7dc;
}

void function_377be0()
{
	data_47e480 = data_46f7e0;
}

void function_377bf0()
{
	data_47e494 = data_46f7e4;
}

void function_377c00()
{
	data_47e4d0 = data_46f7e8;
}

void function_377c10()
{
	data_47e4fc = data_46f840;
}

void function_377c20()
{
	data_47e5ac = data_46fab4;
}

void function_377c30()
{
	data_47e5fc = data_46fab8;
}

void function_377c40()
{
	data_47e64c = data_46fabc;
}

void function_377c50()
{
	data_47e6bc = data_46fac0;
}

void function_377c60()
{
	data_47e730 = data_46fac4;
}

void function_377c70()
{
	data_47e758 = data_46fac8;
}

void function_377c80()
{
	data_47e76c = data_46facc;
}

void function_377c90()
{
	data_47e794 = data_46fad0;
}

void function_377ca0()
{
	data_47e7ac = data_46fb78;
}

void function_377cb0()
{
	data_47e7fc = data_46fb7c;
}

void function_377cc0()
{
	data_47e84c = data_46fb80;
}

void function_377cd0()
{
	data_47e89c = data_46fb84;
}

void function_377ce0()
{
	data_47e90c = data_46fb88;
}

void function_377cf0()
{
	data_47e980 = data_46fb8c;
}

void function_377d00()
{
	data_47e994 = data_46fb90;
}

void function_377d10()
{
	data_47e9a8 = data_46fb90;
}

void function_377d20()
{
	data_47e9bc = data_46fb94;
}

void function_377d30()
{
	data_47e9d4 = data_46fb98;
}

void function_377d40()
{
	data_47ea40 = data_46fb9c;
}

void function_377d50()
{
	data_47ea54 = data_46fba0;
}

void function_377d60()
{
	data_47eb0c = data_46fba4;
}

void function_377d70()
{
	data_47ebfc = data_46fbbc;
}

void function_377d80()
{
	data_47ec4c = data_46fbc0;
}

void function_377d90()
{
	data_47ecbc = data_46fbc4;
}

void function_377da0()
{
	data_47ed0c = data_46fbc8;
}

void function_377db0()
{
	data_47ed5c = data_46fbcc;
}

void function_377dc0()
{
	data_47edac = data_46fbd0;
}

void function_377dd0()
{
	data_47ee6c = data_46fbd4;
}

void function_377de0()
{
	data_47eebc = data_46fbd8;
}

void function_377df0()
{
	data_47efac = data_46fbe0;
}

void function_377e00()
{
	data_557c54 = 1.22173047f;
}

void function_377e20()
{
	data_557c58 = 0.0174532924f;
}

void function_377e40()
{
	data_557c5c = 1.91986215f;
}

void function_377e60()
{
	data_557c60 = 1.22173047f;
}

void function_377e80()
{
	data_557c64 = 0.0174532924f;
}

void function_377ea0()
{
	data_557c68 = 1.91986215f;
}

void function_377ec0()
{
	atexit((void (__cdecl *)())function_3798c0);
}

void function_377ed0()
{
	data_557c70 = 0.0349065848f;
}

void function_377f10()
{
	data_55c284 = 8.96470642f;
}

void function_377f30()
{
	data_55c288 = 1.22173047f;
}

void function_377f50()
{
	data_55c28c = 0.0174532924f;
}

void function_377f70()
{
	data_55c290 = 1.91986215f;
}

void function_377f90()
{
	data_55c294 = 8.96470642f;
}

void function_377fb0()
{
	data_55c298 = 8.96470642f;
}

void function_377fd0()
{
	data_55c29c = 8.96470642f;
}

void function_377ff0()
{
	data_55c2a0 = 1.22173047f;
}

void function_378010()
{
	data_55c2a4 = 0.0174532924f;
}

void function_378030()
{
	data_55c2a8 = 1.91986215f;
}

void function_378050()
{
	data_55c2ac = 1.22173047f;
}

void function_378070()
{
	data_55c2b0 = 0.0174532924f;
}

void function_378090()
{
	data_55c2b4 = 1.91986215f;
}

void function_3780b0()
{
	data_55c2b8 = 1.22173047f;
}

void function_3780d0()
{
	data_55c2bc = 0.0174532924f;
}

void function_3780f0()
{
	data_55c2c0 = 1.91986215f;
}

void function_378110()
{
	data_55c2c4 = 1.22173047f;
}

void function_378130()
{
	data_55c2c8 = 0.0174532924f;
}

void function_378150()
{
	data_55c2cc = 1.91986215f;
}

void function_378180()
{
	data_55c2d4 = 1.22173047f;
}

void function_3781a0()
{
	data_55c2d8 = 0.0174532924f;
}

void function_3781c0()
{
	data_55c2dc = 1.91986215f;
}

void function_378200()
{
	data_55e470 = 6.28318548f;
}

void function_378220()
{
	data_55e474 = 1.22173047f;
}

void function_378240()
{
	data_55e478 = 0.0174532924f;
}

void function_378260()
{
	data_55e47c = 1.91986215f;
}

void function_378280()
{
	data_55e480 = 1.22173047f;
}

void function_3782a0()
{
	data_55e484 = 0.0174532924f;
}

void function_3782c0()
{
	data_55e488 = 1.91986215f;
}

void function_3782e0()
{
	data_55e48c = 1.22173047f;
}

void function_378300()
{
	data_55e490 = 0.0174532924f;
}

void function_378320()
{
	data_55e494 = 1.91986215f;
}

void function_378340()
{
	data_55e498 = 1.22173047f;
}

void function_378360()
{
	data_55e49c = 0.0174532924f;
}

void function_378380()
{
	data_55e4a0 = 1.91986215f;
}

void function_3783a0()
{
	data_55e4a4 = 1.22173047f;
}

void function_3783c0()
{
	data_55e4a8 = 0.0174532924f;
}

void function_3783e0()
{
	data_55e4ac = 1.91986215f;
}

void function_378400()
{
	data_55e4b0 = 1.22173047f;
}

void function_378420()
{
	data_55e4b4 = 0.0174532924f;
}

void function_378440()
{
	data_55e4b8 = 1.91986215f;
}

void function_378460()
{
	data_55e4bc = 1.22173047f;
}

void function_378480()
{
	data_55e4c0 = 0.0174532924f;
}

void function_3784a0()
{
	data_55e4c4 = 1.91986215f;
}

void function_3784c0()
{
	data_55e4cc = data_55e4c8;
}

void function_3784e0()
{
	data_55e4c8 = 1.61803401f;
}

void function_378560()
{
	data_47f7e0 = data_470b48;
}

void function_378570()
{
	data_47f7f4 = data_470b54;
}

void function_378580()
{
	data_47f85c = data_470b60;
}

void function_378590()
{
	data_47f8ac = data_470b64;
}

void function_3785a0()
{
	data_47f8fc = data_470b68;
}

void function_3785b0()
{
	data_47f948 = data_470b6c;
}

void function_3785c0()
{
	data_47faac = data_470c54;
}

void function_3785d0()
{
	data_55e5b0 = 0.052359879f;
}

void function_3785f0()
{
	data_55e5b4 = 0.52359879f;
	data_55e5b8 = 0.959931076f;
}

void function_378620()
{
	data_55e5bc = 0.17453292f;
}

void function_378640()
{
	data_55e5c0 = 0.34906584f;
}

void function_378660()
{
	data_55e5c4 = 0.34906584f;
}

void function_378680()
{
	data_55e5c8 = 0.17453292f;
}

void function_3786a0()
{
	data_55e5cc = 0.0872664601f;
}

void function_3786c0()
{
	data_55e5d0 = 1.22173047f;
}

void function_3786e0()
{
	data_55e5d4 = 0.0174532924f;
}

void function_378700()
{
	data_55e5d8 = 1.91986215f;
}

void function_378720()
{
	data_55e5dc = 4.0f;
}

void function_378740()
{
	data_55e5e0 = 0.125f;
}

void function_378760()
{
	data_55e5e4 = data_55e5dc * 1.41421354f;
}

void function_378780()
{
	data_55e5e8 = 40.0f;
}

void function_3787a0()
{
	data_55e5ec = 1.22173047f;
}

void function_3787c0()
{
	data_55e5f0 = 0.0174532924f;
}

void function_3787e0()
{
	data_55e5f4 = 1.91986215f;
}

void function_378800()
{
	data_55e5f8 = 4.0f;
}

void function_378820()
{
	data_55e5fc = 0.125f;
}

void function_378840()
{
	data_55e600 = data_55e5f8 * 1.41421354f;
}

void function_378860()
{
	data_55e604 = 40.0f;
}

void function_378880()
{
	data_55e608 = 0;
}

void function_378890()
{
	data_55e60c = 1.22173047f;
}

void function_3788b0()
{
	data_55e610 = 0.0174532924f;
}

void function_3788d0()
{
	data_55e614 = 1.91986215f;
}

void function_3788f0()
{
	data_55e618 = 0.166666672f;
}

void function_378910()
{
	data_55e620 = data_55e61c;
}

void function_378a80()
{
	data_55e61c = 1.61803401f;
}

void function_378aa0()
{
	((s_object *)&data_480120)->function_2d9750(data_461de0, 0, 0, 0, 0, 0, 0, 0);
	atexit((void (__cdecl *)())function_3798e0);
}

void function_378ad0()
{
	data_461de8 = data_480174;
	data_480174 = (long)&data_461de4;
}

void function_378af0()
{
	data_461dfc = data_480174;
	data_480174 = (long)&data_461df8;
}

void function_378b10()
{
	data_461e08 = data_480174;
	data_480174 = (long)&data_461e04;
}

void function_378b30()
{
	((s_object *)&data_480184)->function_2d9750((long)&data_412090, 0, 0, 24, 0, 0, (long)&data_411ec8, 6);
	atexit((void (__cdecl *)())function_379900);
}

void function_378b60()
{
	((s_object *)&data_4801ac)->function_2d9750((long)&data_4120a0, (long)&data_480120, (long)&data_411fa8, 32, 0, 0, (long)&data_411f28, 8);
	atexit((void (__cdecl *)())function_3798f0);
}

void function_378ba0()
{
	data_461e80 = data_480174;
	data_480174 = (long)&data_461e7c;
}

void function_378bc0()
{
	((s_object *)&data_48027c)->function_2d9750((long)&data_4123b8, (long)&data_4802a8, (long)&data_412368, 20, 0, 0, (long)&data_412338, 3);
	atexit((void (__cdecl *)())function_379910);
}

void function_378c00()
{
	data_461ee4 = data_480174;
	data_480174 = (long)&data_461ee0;
}

void function_378c20()
{
	((s_object *)&data_4802a8)->function_2d9750((long)&data_412450, (long)&data_4802d0, 0, 8, 0, 0, (long)&data_412438, 1);
	atexit((void (__cdecl *)())function_379920);
}

void function_378c50()
{
	((s_object *)&data_4802d0)->function_2d9750((long)&data_412460, (long)&data_4802f8, 0, 4, 0, 0, 0, 0);
	atexit((void (__cdecl *)())function_379930);
}

void function_378c80()
{
	((s_object *)&data_4802f8)->function_2d9750((long)&data_412490, (long)&data_480120, 0, 4, 0, 0, (long)&data_412474, 1);
	atexit((void (__cdecl *)())function_379940);
}

void function_378cb0()
{
	((s_object *)&data_480320)->function_2d9750((long)&data_4124f8, (long)&data_4802a8, (long)&data_4124d0, 48, 0, 0, (long)&data_4124b0, 2);
	atexit((void (__cdecl *)())function_379950);
}

void function_378cf0()
{
	((s_object *)&data_480348)->function_2d9750((long)&data_412520, (long)&data_4802a8, (long)&data_412508, 8, 0, 0, 0, 0);
	atexit((void (__cdecl *)())function_379960);
}

void function_378d20()
{
	((s_object *)&data_480370)->function_2d9750((long)&data_412574, (long)&data_4802f8, (long)&data_412550, 80, 0, 0, (long)&data_412530, 2);
	atexit((void (__cdecl *)())function_379970);
}

void function_378d60()
{
	((s_object *)&data_48039c)->function_2d9750((long)&data_4130d4, (long)&data_48057c, (long)&data_413090, 132, 0, 0, (long)&data_413070, 2);
	atexit((void (__cdecl *)())function_379980);
}

void function_378da0()
{
	((s_object *)&data_4803c4)->function_2d9750((long)&data_4130e4, (long)&data_4802f8, 0, 4, 0, 0, 0, 0);
	atexit((void (__cdecl *)())function_379990);
}

void function_378dd0()
{
	((s_object *)&data_4803ec)->function_2d9750((long)&data_4131a8, (long)&data_4802f8, (long)&data_413178, 8, 0, 0, (long)&data_413168, 1);
	atexit((void (__cdecl *)())function_3799a0);
}

void function_378e10()
{
	((s_object *)&data_480414)->function_2d9750((long)&data_4131dc, (long)&data_4802f8, 0, 8, 0, 0, (long)&data_4131bc, 1);
	atexit((void (__cdecl *)())function_3799b0);
}

void function_378e40()
{
	((s_object *)&data_48043c)->function_2d9750((long)&data_41321c, (long)&data_4802d0, (long)&data_4131fc, 16, 0, 0, (long)&data_4131ec, 1);
	atexit((void (__cdecl *)())function_3799c0);
}

void function_378e80()
{
	((s_object *)&data_480464)->function_2d9750((long)&data_413284, (long)&data_4802a8, (long)&data_413264, 64, 0, 0, (long)&data_413234, 3);
	atexit((void (__cdecl *)())function_3799d0);
}

void function_378ec0()
{
	((s_object *)&data_48048c)->function_2d9750((long)&data_4132e8, (long)&data_4802a8, (long)&data_4132b4, 32, 0, 0, (long)&data_413294, 2);
	atexit((void (__cdecl *)())function_3799e0);
}

void function_378f00()
{
	((s_object *)&data_4804b4)->function_2d9750((long)&data_413360, (long)&data_4803c4, (long)&data_413324, 28, 0, 0, (long)&data_413304, 2);
	atexit((void (__cdecl *)())function_3799f0);
}

void function_378f40()
{
	((s_object *)&data_4804dc)->function_2d9750((long)&data_41336c, (long)&data_4802f8, 0, 4, 0, 0, 0, 0);
	atexit((void (__cdecl *)())function_379a00);
}

void function_378f70()
{
	((s_object *)&data_480504)->function_2d9750((long)&data_4133ac, (long)&data_480414, (long)&data_413394, 12, 0, 0, (long)&data_413384, 1);
	atexit((void (__cdecl *)())function_379a10);
}

void function_378fb0()
{
	((s_object *)&data_48052c)->function_2d9750((long)&data_41340c, (long)&data_4802f8, (long)&data_4133e0, 12, 0, 0, (long)&data_4133c0, 2);
	atexit((void (__cdecl *)())function_379a20);
}

void function_378ff0()
{
	((s_object *)&data_480554)->function_2d9750((long)&data_41344c, (long)&data_4802a8, (long)&data_413428, 32, 0, 0, (long)&data_413418, 1);
	atexit((void (__cdecl *)())function_379a30);
}

void function_379030()
{
	((s_object *)&data_48057c)->function_2d9750((long)&data_413564, (long)&data_480120, 0, 1, 0, 0, 0, 0);
	atexit((void (__cdecl *)())function_379a40);
}

void function_379060()
{
	((s_object *)&data_4805a4)->function_301a50();
	atexit((void (__cdecl *)())function_379a50);
}

void function_3790a0()
{
	((s_object *)&data_4805b8)->function_2d9750((long)&data_41380c, (long)&data_480b18, (long)&data_4137f4, 96, 0, 0, 0, 0);
	atexit((void (__cdecl *)())function_379a60);
}

void function_3790d0()
{
	((s_object *)&data_4805e0)->function_2d9750((long)&data_413fa4, (long)&data_480120, (long)&data_413bf8, 144, (long)&data_461f30, 1, (long)&data_413a58, 26);
	atexit((void (__cdecl *)())function_379a70);
}

void function_379110()
{
	((s_object *)&data_480608)->function_2d9750((long)&data_414304, (long)&data_480b40, (long)&data_414108, 192, (long)&data_461f34, 2, (long)&data_414038, 13);
	atexit((void (__cdecl *)())function_379a80);
}

void function_379150()
{
	((s_object *)&data_480630)->function_2d9750((long)&data_4144e4, (long)&data_480af0, (long)&data_4144c4, 64, 0, 0, (long)&data_4144a4, 2);
	atexit((void (__cdecl *)())function_379a90);
}

void function_379190()
{
	((s_object *)&data_480658)->function_2d9750((long)&data_4146d0, (long)&data_480bc0, (long)&data_4145f8, 144, 0, 0, (long)&data_414538, 12);
	atexit((void (__cdecl *)())function_379aa0);
}

void function_3791d0()
{
	((s_object *)&data_480680)->function_2d9750((long)&data_414840, (long)&data_480bc0, (long)&data_4147c8, 144, 0, 0, (long)&data_414728, 10);
	atexit((void (__cdecl *)())function_379ab0);
}

void function_379210()
{
	((s_object *)&data_4806a8)->function_2d9750((long)&data_4148f8, (long)&data_480bc0, (long)&data_4148e0, 96, 0, 0, (long)&data_414890, 5);
	atexit((void (__cdecl *)())function_379ac0);
}

void function_379250()
{
	((s_object *)&data_4806d0)->function_2d9750((long)&data_414970, (long)&data_480bc0, (long)&data_414958, 48, 0, 0, (long)&data_414938, 2);
	atexit((void (__cdecl *)())function_379ad0);
}

void function_379290()
{
	((s_object *)&data_4806f8)->function_2d9750((long)&data_414a98, (long)&data_480be8, (long)&data_414a08, 20, 0, 0, (long)&data_4149b8, 5);
	atexit((void (__cdecl *)())function_379ae0);
}

void function_3792d0()
{
	((s_object *)&data_480720)->function_2d9750((long)&data_414b34, (long)&data_480bc0, (long)&data_414b0c, 64, 0, 0, (long)&data_414adc, 3);
	atexit((void (__cdecl *)())function_379af0);
}

void function_379310()
{
	((s_object *)&data_480748)->function_2d9750((long)&data_414c8c, (long)&data_480bc0, (long)&data_414c08, 160, 0, 0, (long)&data_414b78, 9);
	atexit((void (__cdecl *)())function_379b00);
}

void function_379350()
{
	((s_object *)&data_480770)->function_315700();
	atexit((void (__cdecl *)())function_379b30);
}

void function_379370()
{
	((s_object *)&data_480880)->function_3155d0();
	atexit((void (__cdecl *)())function_379b20);
}

void function_379390()
{
	((s_object *)&data_480990)->function_31c000();
	atexit((void (__cdecl *)())function_379b10);
}

void function_3793b0()
{
	((s_object *)&data_480aa0)->function_2d9750((long)&data_414e6c, 0, 0, 8, 0, 0, (long)&data_414d64, 2);
	atexit((void (__cdecl *)())function_379b50);
}

void function_3793e0()
{
	((s_object *)&data_480ac8)->function_2d9750((long)&data_414e78, (long)&data_480120, 0, 24, (long)&data_461f3c, 1, (long)&data_414d88, 4);
	atexit((void (__cdecl *)())function_379b40);
}

void function_379420()
{
	((s_object *)&data_480af0)->function_2d9750((long)&data_414e88, (long)&data_480ac8, 0, 24, 0, 0, 0, 0);
	atexit((void (__cdecl *)())function_379b60);
}

void function_379450()
{
	((s_object *)&data_480b18)->function_2d9750((long)&data_414ea4, (long)&data_480af0, 0, 96, 0, 0, (long)&data_414e94, 1);
	atexit((void (__cdecl *)())function_379b70);
}

void function_379480()
{
	((s_object *)&data_480b40)->function_2d9750((long)&data_414fa8, (long)&data_480ac8, 0, 28, (long)&data_461f40, 1, (long)&data_414ee8, 2);
	atexit((void (__cdecl *)())function_379b80);
}

void function_3794c0()
{
	((s_object *)&data_480b68)->function_2d9750((long)&data_4150a4, (long)&data_480120, 0, 4, 0, 0, (long)&data_415094, 1);
	atexit((void (__cdecl *)())function_379b90);
}

void function_3794f0()
{
	((s_object *)&data_480b90)->function_2d9750((long)&data_4150f0, (long)&data_480120, 0, 12, 0, 0, (long)&data_4150b0, 3);
	atexit((void (__cdecl *)())function_379ba0);
}

void function_379520()
{
	((s_object *)&data_480bb8)->function_3192c0();
	atexit((void (__cdecl *)())function_379bb0);
}

void function_379540()
{
	((s_object *)&data_480bc0)->function_2d9750((long)&data_41532c, (long)&data_480b90, 0, 12, 0, 0, 0, 0);
	atexit((void (__cdecl *)())function_379bc0);
}

void function_379570()
{
	((s_object *)&data_480be8)->function_2d9750((long)&data_41538c, (long)&data_480c10, 0, 1, 0, 0, 0, 0);
	atexit((void (__cdecl *)())function_379bd0);
}

void function_3795a0()
{
	((s_object *)&data_480c10)->function_2d9750((long)&data_4153a4, (long)&data_480120, 0, 1, 0, 0, 0, 0);
	atexit((void (__cdecl *)())function_379be0);
}

void function_3795d0()
{
	((s_object *)&data_480c38)->function_2d9750((long)&data_41541c, (long)&data_480be8, (long)&data_415404, 1, 0, 0, 0, 0);
	atexit((void (__cdecl *)())function_379bf0);
}

void function_379600()
{
	atexit((void (__cdecl *)())function_379c10);
}

void function_379610()
{
	((s_object *)&data_480f7c)->function_32ae90(0x1000, 256);
	atexit((void (__cdecl *)())function_379c20);
}

void function_379630()
{
	data_466ddc = data_480174;
	data_480174 = (long)&data_466dd8;
}

void function_379650()
{
	data_466de8 = data_480174;
	data_480174 = (long)&data_466de4;
}

void function_379670()
{
	data_466df4 = data_480174;
	data_480174 = (long)&data_466df0;
}

void function_379690()
{
	((s_object *)&data_484b4c)->function_2d9750((long)&data_43e55c, (long)&data_48057c, (long)&data_43e544, 1, 0, 0, 0, 0);
	atexit((void (__cdecl *)())function_379c40);
}

void function_3796c0()
{
}

void function_3796f0()
{
}

void function_379700()
{
}

void function_379710()
{
}

void function_379730()
{
}

void function_379740()
{
}

void function_379750()
{
	data_4797b0 = (long)&data_450fa0;
}

void function_379760()
{
	data_4797b4 = (long)&data_451058;
}

void function_379770()
{
	data_4797b8 = (long)&data_451188;
}

void function_379780()
{
	data_4797bc = (long)&data_451240;
}

void function_379790()
{
	data_4797c0 = (long)&data_451318;
}

void function_3797a0()
{
	data_4797c4 = (long)&data_451410;
}

void function_3797b0()
{
	data_4797c8 = (long)&data_4514e8;
}

void function_3797c0()
{
	data_4797cc = (long)&data_4516a8;
}

void function_3797d0()
{
	data_4797dc = (long)&data_4517a8;
}

void function_3797e0()
{
	data_4797e0 = (long)&data_451b18;
}

void function_3797f0()
{
	data_47980c = (long)&data_451f68;
}

void function_379800()
{
	data_479810 = (long)&data_452030;
}

void function_379810()
{
	data_479814 = (long)&data_4520f0;
}

void function_379820()
{
	data_479818 = (long)&data_452210;
}

void function_379830()
{
	data_47982c = (long)&data_451f68;
}

void function_379840()
{
	data_479848 = (long)&data_452788;
}

void function_379850()
{
	data_47984c = (long)&data_452848;
}

void function_379860()
{
}

void function_379870()
{
}

void function_3798a0()
{
	data_4798b0 = (long)&data_453760;
}

void function_3798b0()
{
}

void function_3798e0()
{
	((s_object *)&data_480120)->function_3192b0();
}

void function_3798f0()
{
	((s_object *)&data_4801ac)->function_3192b0();
}

void function_379900()
{
	((s_object *)&data_480184)->function_3192b0();
}

void function_379910()
{
	((s_object *)&data_48027c)->function_3192b0();
}

void function_379920()
{
	((s_object *)&data_4802a8)->function_3192b0();
}

void function_379930()
{
	((s_object *)&data_4802d0)->function_3192b0();
}

void function_379940()
{
	((s_object *)&data_4802f8)->function_3192b0();
}

void function_379950()
{
	((s_object *)&data_480320)->function_3192b0();
}

void function_379960()
{
	((s_object *)&data_480348)->function_3192b0();
}

void function_379970()
{
	((s_object *)&data_480370)->function_3192b0();
}

void function_379980()
{
	((s_object *)&data_48039c)->function_3192b0();
}

void function_379990()
{
	((s_object *)&data_4803c4)->function_3192b0();
}

void function_3799a0()
{
	((s_object *)&data_4803ec)->function_3192b0();
}

void function_3799b0()
{
	((s_object *)&data_480414)->function_3192b0();
}

void function_3799c0()
{
	((s_object *)&data_48043c)->function_3192b0();
}

void function_3799d0()
{
	((s_object *)&data_480464)->function_3192b0();
}

void function_3799e0()
{
	((s_object *)&data_48048c)->function_3192b0();
}

void function_3799f0()
{
	((s_object *)&data_4804b4)->function_3192b0();
}

void function_379a00()
{
	((s_object *)&data_4804dc)->function_3192b0();
}

void function_379a10()
{
	((s_object *)&data_480504)->function_3192b0();
}

void function_379a20()
{
	((s_object *)&data_48052c)->function_3192b0();
}

void function_379a30()
{
	((s_object *)&data_480554)->function_3192b0();
}

void function_379a40()
{
	((s_object *)&data_48057c)->function_3192b0();
}

void function_379a50()
{
	((s_object *)&data_4805a4)->function_318970();
}

void function_379a60()
{
	((s_object *)&data_4805b8)->function_3192b0();
}

void function_379a70()
{
	((s_object *)&data_4805e0)->function_3192b0();
}

void function_379a80()
{
	((s_object *)&data_480608)->function_3192b0();
}

void function_379a90()
{
	((s_object *)&data_480630)->function_3192b0();
}

void function_379aa0()
{
	((s_object *)&data_480658)->function_3192b0();
}

void function_379ab0()
{
	((s_object *)&data_480680)->function_3192b0();
}

void function_379ac0()
{
	((s_object *)&data_4806a8)->function_3192b0();
}

void function_379ad0()
{
	((s_object *)&data_4806d0)->function_3192b0();
}

void function_379ae0()
{
	((s_object *)&data_4806f8)->function_3192b0();
}

void function_379af0()
{
	((s_object *)&data_480720)->function_3192b0();
}

void function_379b00()
{
	((s_object *)&data_480748)->function_3192b0();
}

void function_379b10()
{
	((s_object *)&data_480990)->function_315510();
}

void function_379b20()
{
	((s_object *)&data_480880)->function_3156c0();
}

void function_379b30()
{
	((s_object *)&data_480770)->function_3156c0();
}

void function_379b40()
{
	((s_object *)&data_480ac8)->function_3192b0();
}

void function_379b50()
{
	((s_object *)&data_480aa0)->function_3192b0();
}

void function_379b60()
{
	((s_object *)&data_480af0)->function_3192b0();
}

void function_379b70()
{
	((s_object *)&data_480b18)->function_3192b0();
}

void function_379b80()
{
	((s_object *)&data_480b40)->function_3192b0();
}

void function_379b90()
{
	((s_object *)&data_480b68)->function_3192b0();
}

void function_379ba0()
{
	((s_object *)&data_480b90)->function_3192b0();
}

void function_379bb0()
{
	((s_object *)&data_480bb8)->function_3192b0();
}

void function_379bc0()
{
	((s_object *)&data_480bc0)->function_3192b0();
}

void function_379bd0()
{
	((s_object *)&data_480be8)->function_3192b0();
}

void function_379be0()
{
	((s_object *)&data_480c10)->function_3192b0();
}

void function_379bf0()
{
	((s_object *)&data_480c38)->function_3192b0();
}

void function_379bfa()
{
	((s_object *)&data_480c80)->function_3202df();
}

void function_379c10()
{
	data_462cbc = (long)&data_41661c;
}

void function_379c20()
{
	((s_object *)&data_480f7c)->function_32b070();
}

void function_379c30()
{
	((s_object *)&data_480f90)->function_32ed60();
}

void function_379c40()
{
	((s_object *)&data_484b4c)->function_3192b0();
}

