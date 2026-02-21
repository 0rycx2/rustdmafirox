union DWSPLITTER {
	unsigned long long full;
	struct { unsigned long low; unsigned long high; };
};

#define LODWORD(x) ((DWSPLITTER*)&x)->low
#define HIDWORD(x) ((uint32_t)(((uint64_t)(x) >> 32) & 0xFFFFFFFF))
#define COERCE_FLOAT(value) (*reinterpret_cast<float*>(&value))
#define __int128 uint64_t
#define _OWORD uint32_t
#define _BYTE  uint8_t
#define _WORD  uint16_t
#define _DWORD uint32_t
#define _QWORD uint64_t
#define BYTEn(x, n)   (*((_BYTE*)&(x)+n))
#define LAST_IND(x,part_type)    (sizeof(x)/sizeof(part_type) - 1)
#define HIGH_IND(x,part_type)  LAST_IND(x,part_type)
#define HIBYTE(x) BYTEn(x,HIGH_IND(x,_BYTE))
#define TEST_BITD(value, bit) ((value) & (1 << (bit)))
#define BIT_TEST(value, bit) ((value) & (1 << ((bit) & 0x1F)))

inline uintptr_t Il2cppGetHandle(int32_t ObjectHandleID) {
	uint64_t rdi_1 = ((uint64_t)(ObjectHandleID >> 3));
	uint64_t rcx_1 = ((uint64_t)((ObjectHandleID & 7) - 1));
	uintptr_t ObjectArray = read<uintptr_t>((rcx_1 * 0x28) + (game->GameAssembly + O::ghandle + 0x8)) + (rdi_1 << 3);
	if (read<uint8_t>((rcx_1 * 0x28) + (game->GameAssembly + O::ghandle + 0x14)) > 1)
	{
		return read<uintptr_t>(ObjectArray);
	}
	else
	{
		uint32_t eax = read<uint32_t>(ObjectArray);
		eax = ~eax;
		return eax;
	}
}

// Legacy aliases for backward compatibility - these read from address+0x18, decrypt, then resolve handle
uint64_t BaseNetworkableKey(uint64_t address)
{
	std::uint32_t r8d = 0, eax = 0, ecx = 0, edx = 0; // initialize r8d, eax, ecx, edx
	std::uintptr_t rax = read<std::uintptr_t>(address + 0x18); // rax = *(_QWORD *)(a1 + 0x18)
	std::uintptr_t* rdx = &rax; // rdx points to rax
	// unhandled: push rbx
	r8d = 0x02; // mov r8d, 0x02
	do { // start of loop
		ecx = *(std::uint32_t*)(rdx); // mov ecx, [rdx]
		rdx = (std::uintptr_t*)((char*)rdx + 0x04); // lea rdx, [rdx+0x04]
		ecx += 0x2B1979B2; // add ecx, 0x2B1979B2
		ecx ^= 0xDB4EE95A; // xor ecx, 0xDB4EE95A
		eax = ecx; // mov eax, ecx
		ecx <<= 0x14; // shl ecx, 0x14
		eax >>= 0x0C; // shr eax, 0x0C
		eax |= ecx; // or eax, ecx
		*((std::uint32_t*)rdx - 1) = eax; // mov [rdx-0x04], eax
		r8d -= 0x01; // sub r8d, 0x01
	} while (r8d); // end of loop

	return Il2cppGetHandle(rax);
}

uint64_t DecryptList(uint64_t address)
{
	std::uint32_t r8d = 0, eax = 0, ecx = 0, edx = 0; // initialize r8d, eax, ecx, edx
	std::uintptr_t rax = read<std::uintptr_t>(address + 0x18); // rax = *(_QWORD *)(a1 + 0x18)
	std::uintptr_t* rdx = &rax; // rdx points to rax
	// unhandled: push rbx
	r8d = 0x02; // mov r8d, 0x02
	do { // start of loop
		ecx = *(std::uint32_t*)(rdx); // mov ecx, [rdx]
		eax = *(std::uint32_t*)(rdx); // mov eax, [rdx]
		rdx = (std::uintptr_t*)((char*)rdx + 0x04); // lea rdx, [rdx+0x04]
		eax <<= 0x05; // shl eax, 0x05
		ecx >>= 0x1B; // shr ecx, 0x1B
		ecx |= eax; // or ecx, eax
		ecx += 0x98CEA3D; // add ecx, 0x98CEA3D
		eax = ecx; // mov eax, ecx
		ecx <<= 0x0E; // shl ecx, 0x0E
		eax >>= 0x12; // shr eax, 0x12
		eax |= ecx; // or eax, ecx
		eax += 0x2F0E9DEE; // add eax, 0x2F0E9DEE
		*((std::uint32_t*)rdx - 1) = eax; // mov [rdx-0x04], eax
		r8d -= 0x01; // sub r8d, 0x01
	} while (r8d); // end of loop
	return Il2cppGetHandle(rax);
}

uint64_t DecryptPlayerInventory(uint64_t address)
{
	std::uint32_t r8d = 0, eax = 0, ecx = 0, edx = 0; // initialize r8d, eax, ecx, edx
	std::uintptr_t rax = read<std::uintptr_t>(address + 0x18); // rax = *(_QWORD *)(a1 + 0x18)
	std::uintptr_t* rdx = &rax; // rdx points to rax
	// unhandled: push rbx
	r8d = 0x02; // mov r8d, 0x02
	do { // start of loop
		eax = *(std::uint32_t*)(rdx); // mov eax, [rdx]
		rdx = (std::uintptr_t*)((char*)rdx + 0x04); // lea rdx, [rdx+0x04]
		eax ^= 0x2712E737; // xor eax, 0x2712E737
		eax -= 0x7173C5AC; // sub eax, 0x7173C5AC
		eax ^= 0x5EC0AE19; // xor eax, 0x5EC0AE19
		eax -= 0x1916B3A4; // sub eax, 0x1916B3A4
		*((std::uint32_t*)rdx - 1) = eax; // mov [rdx-0x04], eax
		r8d -= 0x01; // sub r8d, 0x01
	} while (r8d); // end of loop

	return Il2cppGetHandle(rax);
}

uint64_t DecryptPlayerEyes(uint64_t address)
{
	std::uint32_t r8d = 0, eax = 0, ecx = 0, edx = 0; // initialize r8d, eax, ecx, edx
	std::uintptr_t rax = read<std::uintptr_t>(address + 0x18); // rax = *(_QWORD *)(a1 + 0x18)
	std::uintptr_t* rdx = &rax; // rdx points to rax
	// unhandled: push rbx
	r8d = 0x02; // mov r8d, 0x02
	do { // start of loop
		ecx = *(std::uint32_t*)(rdx); // mov ecx, [rdx]
		eax = *(std::uint32_t*)(rdx); // mov eax, [rdx]
		rdx = (std::uintptr_t*)((char*)rdx + 0x04); // lea rdx, [rdx+0x04]
		ecx >>= 0x04; // shr ecx, 0x04
		eax <<= 0x1C; // shl eax, 0x1C
		ecx |= eax; // or ecx, eax
		ecx -= 0x2ADDD303; // sub ecx, 0x2ADDD303
		ecx ^= 0x749ED3AD; // xor ecx, 0x749ED3AD
		eax = ecx; // mov eax, ecx
		ecx <<= 0x10; // shl ecx, 0x10
		eax >>= 0x10; // shr eax, 0x10
		eax |= ecx; // or eax, ecx
		*((std::uint32_t*)rdx - 1) = eax; // mov [rdx-0x04], eax
		r8d -= 0x01; // sub r8d, 0x01
	} while (r8d); // end of loop
	return Il2cppGetHandle(rax);
}

std::uintptr_t DecryptClActiveItem(std::uintptr_t a1)
{
	std::uint32_t r8d = 0, eax = 0, ecx = 0, edx = 0; // initialize r8d, eax, ecx, edx
	std::uintptr_t rax = a1; // rax = a1
	std::uintptr_t* rdx = &rax; // rdx points to rax
	// unhandled: push rbx
	r8d = 0x02; // mov r8d, 0x02
	do { // start of loop
		eax = *(std::uint32_t*)(rdx); // mov eax, [rdx]
		rdx = (std::uintptr_t*)((char*)rdx + 0x04); // lea rdx, [rdx+0x04]
		eax += 0xC5BDE933; // add eax, 0xC5BDE933
		ecx = eax; // mov ecx, eax
		eax <<= 0x18; // shl eax, 0x18
		ecx >>= 0x08; // shr ecx, 0x08
		ecx |= eax; // or ecx, eax
		ecx += 0x5959A37; // add ecx, 0x5959A37
		*((std::uint32_t*)rdx - 1) = ecx; // mov [rdx-0x04], ecx
		r8d -= 0x01; // sub r8d, 0x01
	} while (r8d); // end of loop

	return rax; // return rax
}


