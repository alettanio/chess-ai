#include "Core/Functions.hpp"
#include "Core/Core.h"

BppClassRegistry& BppClassRegistry::Get() {
    static BppClassRegistry Instance;
    return Instance;
}

union uif32
	{
	uif32() :
		i(0)
	{}

	uif32(float f_) :
		f(f_)
	{}

    uif32(unsigned int i_) :
		i(i_)
	{}

	float f;
	unsigned int i;
};

float overflow()
{
	volatile float f = 1e10;

	for(int i = 0; i < 10; ++i)
		f = f * f;
	return f;
}

uint16_t toFloat16(float const& f){
	uif32 Entry;
	Entry.f = f;
	int i = static_cast<int>(Entry.i);

	int s =  (i >> 16) & 0x00008000;
	int e = ((i >> 23) & 0x000000ff) - (127 - 15);
	int m =   i        & 0x007fffff;

		if(e <= 0)
		{
			if(e < -10)
			{
				return static_cast<uint16_t>(s);
			}
			m = (m | 0x00800000) >> (1 - e);

			if(m & 0x00001000)
				m += 0x00002000;

			return static_cast<uint16_t>(s | (m >> 13));
		}
		else if(e == 0xff - (127 - 15))
		{
			if(m == 0)
			{
				return static_cast<uint16_t>(s | 0x7c00);
			}
			else
			{
				m >>= 13;

				return static_cast<uint16_t>(s | 0x7c00 | m | (m == 0));
			}
		}
		else
		{

			if(m &  0x00001000)
			{
				m += 0x00002000;

				if(m & 0x00800000)
				{
					m =  0;
					e += 1;
				}
			}

			if (e > 30)
			{
				overflow();

				return static_cast<uint16_t>(s | 0x7c00);
			}

			return static_cast<uint16_t>(s | (e << 10) | (m >> 13));
        }
}