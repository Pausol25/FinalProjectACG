#include "arealightsource.h"
#include "../core/hemisphericalsampler.h"

AreaLightSource::AreaLightSource(Square* areaLightsource_) :
    myAreaLightsource(areaLightsource_)
{ }



Vector3D AreaLightSource::getIntensity() const
{
    return myAreaLightsource->getMaterial().getEmissiveRadiance();
}


Vector3D AreaLightSource::sampleLightPosition()   const
{
    double x1 = HemisphericalSampler::myRandomDouble();
    double x2 = HemisphericalSampler::myRandomDouble();

    Vector3D randomPos = myAreaLightsource->corner 
                       + (myAreaLightsource->v1 * x1) 
                       + (myAreaLightsource->v2 * x2);

    return randomPos;
}

